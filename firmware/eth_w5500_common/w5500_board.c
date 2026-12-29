#include "w5500_board.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_eth_mac_spi.h"
#include "esp_mac.h"
#include "esp_eth_phy.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define W5500_CS    GPIO_NUM_14
#define W5500_RST   GPIO_NUM_9
#define W5500_INT   GPIO_NUM_10
#define W5500_MISO  GPIO_NUM_12
#define W5500_MOSI  GPIO_NUM_11
#define W5500_SCK   GPIO_NUM_13
#define W5500_HOST  SPI2_HOST

static const char *TAG = "w5500_board";

esp_err_t w5500_board_initialize(bool hardware_reset,
                                 esp_eth_handle_t *eth_handle,
                                 esp_netif_t **eth_netif)
{
    if (eth_handle == NULL || eth_netif == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (hardware_reset) {
        gpio_config_t reset_config = {
            .pin_bit_mask = 1ULL << W5500_RST,
            .mode = GPIO_MODE_OUTPUT,
        };
        ESP_ERROR_CHECK(gpio_config(&reset_config));
        gpio_set_level(W5500_RST, 0);
        vTaskDelay(pdMS_TO_TICKS(100));
        gpio_set_level(W5500_RST, 1);
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    spi_bus_config_t bus_config = {
        .mosi_io_num = W5500_MOSI,
        .miso_io_num = W5500_MISO,
        .sclk_io_num = W5500_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(W5500_HOST, &bus_config,
                                           SPI_DMA_CH_AUTO), TAG, "SPI init");

    spi_device_interface_config_t device_config = {
        .mode = 0,
        .clock_speed_hz = 20 * 1000 * 1000,
        .queue_size = 20,
        .spics_io_num = W5500_CS,
    };
    eth_w5500_config_t w5500_config =
        ETH_W5500_DEFAULT_CONFIG(W5500_HOST, &device_config);
    w5500_config.int_gpio_num = W5500_INT;

    eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();

    esp_err_t isr_result = gpio_install_isr_service(0);
    if (isr_result != ESP_OK && isr_result != ESP_ERR_INVALID_STATE) {
        return isr_result;
    }

    phy_config.phy_addr = 1;
    phy_config.reset_gpio_num = -1;

    esp_eth_mac_t *mac = esp_eth_mac_new_w5500(&w5500_config, &mac_config);
    esp_eth_phy_t *phy = esp_eth_phy_new_w5500(&phy_config);
    if (mac == NULL || phy == NULL) {
        return ESP_ERR_NO_MEM;
    }

    esp_eth_config_t eth_config = ETH_DEFAULT_CONFIG(mac, phy);
    ESP_ERROR_CHECK(esp_eth_driver_install(&eth_config, eth_handle));
    uint8_t mac_address[6];
    ESP_ERROR_CHECK(esp_read_mac(mac_address, ESP_MAC_ETH));
    ESP_ERROR_CHECK(esp_eth_ioctl(*eth_handle, ETH_CMD_S_MAC_ADDR,
                                  (void *)mac_address));

    esp_netif_config_t netif_config = ESP_NETIF_DEFAULT_ETH();
    *eth_netif = esp_netif_new(&netif_config);
    if (*eth_netif == NULL) {
        return ESP_ERR_NO_MEM;
    }
    esp_eth_netif_glue_handle_t glue = esp_eth_new_netif_glue(*eth_handle);
    return esp_netif_attach(*eth_netif, glue);
}

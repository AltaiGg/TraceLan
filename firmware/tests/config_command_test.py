from pathlib import Path
import tempfile,subprocess
root=Path(__file__).resolve().parent.parent;cjson=Path('/Users/zhonghao/esp/esp-idf/components/json/cJSON')
with tempfile.TemporaryDirectory(prefix='probe-config-command-') as folder:
 p=Path(folder);(p/'esp_netif.h').write_text('#pragma once\n#include <stdbool.h>\ntypedef void esp_netif_t;\n')
 b=p/'test'
 subprocess.run(['cc','-std=c11','-Wno-deprecated-declarations','-fsanitize=address,undefined','-I',str(p),'-I',str(root/'main'),'-I',str(cjson),str(root/'tests/config_command_test.c'),str(root/'main/config_command.c'),str(cjson/'cJSON.c'),'-lm','-o',str(b)],check=True)
 subprocess.run([str(b)],check=True)

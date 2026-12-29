from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parent.parent
with tempfile.TemporaryDirectory(prefix='probe-dns-check-') as folder:
 t=Path(folder);(t/'lwip').mkdir()
 (t/'esp_random.h').write_text('unsigned esp_random(void);\n')
 (t/'esp_timer.h').write_text('#include <stdint.h>\nint64_t esp_timer_get_time(void);\n')
 (t/'lwip/sockets.h').write_text('''#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <unistd.h>
int fake_socket(int,int,int);int fake_bind(int,const struct sockaddr*,socklen_t);int fake_connect(int,const struct sockaddr*,socklen_t);int fake_setsockopt(int,int,int,const void*,socklen_t);ssize_t fake_send(int,const void*,size_t,int);ssize_t fake_recv(int,void*,size_t,int);int fake_close(int);
#define socket fake_socket
#define bind fake_bind
#define connect fake_connect
#define setsockopt fake_setsockopt
#define send fake_send
#define recv fake_recv
#define close fake_close
''')
 b=t/'test'
 subprocess.run(['cc','-std=c11','-fsanitize=address,undefined','-I',str(t),'-I',str(root/'main'),str(root/'tests/dns_check_test.c'),str(root/'main/dns_check.c'),str(root/'main/net_packets.c'),'-o',str(b)],check=True)
 subprocess.run([str(b)],check=True,timeout=10)

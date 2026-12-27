// SPDX-License-Identifier: GPL-2.0
#include "net/httpd.c"
bool air5_transfer_busy;
bool is_memory_region_available(uintptr_t a, size_t n) { return true; }
void led_control(led_op_t op, const char *label) {}
void led_control_all(led_op_t op) {}
int tcp_send_data(const void *conn, const void *data, uint32_t size) {return 0;}
ulong get_timer(ulong base) {return 0;}
static unsigned char payload[8192] __attribute__((aligned(128),section(".body")));
int main(void)
{
    static struct httpd_tcp_pdata pdata;
    struct tcp_cb_data cb = {.pdata=&pdata};
    static char buf[9000]="POST /air5/restore HTTP/1.1\r\nHost: 192.168.1.1\r\nContent-Length: 8192\r\nX-Air5-Action: /air5/restore\r\nX-Air5-SHA256: 1111111111111111111111111111111111111111111111111111111111111111\r\n\r\n";
    int n=strlen(buf), k;
    for(k=0;k<8192;k++)buf[n+k]=(char)(k*71);
    for(k=1;k<n;k++) {
        memset(&pdata,0,sizeof(pdata));
        cb.data=buf;cb.datalen=k;
        if(!httpd_recv_hdr(NULL,&cb))return 1;
        cb.data=buf+k;cb.datalen=n-k+50;
        if(!httpd_recv_hdr(NULL,&cb) || !pdata.is_uploading || strlen(pdata.request.sha256)!=64)return 2;
        cb.data=buf+n+50;cb.datalen=8192-50;
        if(httpd_recv_payload(NULL,&cb)||memcmp(buf+n,payload,8192)||air5_upload_busy())return 3;
    }
    printf("%d split header positions passed\n",n-1);
    return 0;
}
void flush_cache(ulong start, ulong size) {}

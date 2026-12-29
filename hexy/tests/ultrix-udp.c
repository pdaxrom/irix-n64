/* Built with the Ultrix RAM-root SDK. Peer lives entirely inside Verilator. */
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <stdio.h>
int main(void)
{
    struct sockaddr_in a;
    int s, i, j;
    unsigned char data[1472], reply[1472];
    bzero(&a,sizeof(a));
    a.sin_family=AF_INET;
    a.sin_port=htons(7000);
    a.sin_addr.s_addr=htonl(0x0a000002);
    s=socket(AF_INET,SOCK_DGRAM,0);
    if(s<0 || connect(s,(struct sockaddr *)&a,sizeof(a))) {
        perror("udp connect");
        return 1;
    }
    alarm(5);
    for (i=0;i<8;i++) {
        int n=i<4?40+i:1465+i;
        for(j=0;j<n;j++) data[j]=i+j*17;
        if(send(s,data,n,0)!=n || recv(s,reply,sizeof(reply),0)!=n ||
           bcmp(data,reply,n)) {
            perror("udp echo");
            return 2;
        }
    }
    puts("ULTRIX UDP 8/8 PASS");
    return 0;
}

// Included inside Phy in the isolated services test only. Use the Ares
// peer's DHCP exchange unmodified except for the platform clock and login log.
struct Lease {
    using Frame = Bytes;
    Frame packet, reply;
    unsigned xid = 0, dhcp = 0;
    enum class TimeMode { None, DHCP };
    TimeMode timeMode = TimeMode::None;
    bool dropped = false, dropRenewal = false;
    static constexpr unsigned char guest[] = {2,0x50,0x4d,0x41,0x58,0x63};
    static constexpr unsigned char host[] = {2,0,0,0,0,2};
    static constexpr unsigned char guestIP[] = {192,0,2,2};
    static constexpr unsigned char hostIP[] = {192,0,2,1};
    static constexpr unsigned char renewedDNS[] = {203,0,113,53};
    static unsigned word(const unsigned char *p) {return (p[0]<<8)|p[1];}
    static void put(unsigned char *p, unsigned n) {p[0]=n>>8; p[1]=n;}
    static unsigned checksum(const unsigned char *p, unsigned n) {return Phy::sum(p,n);}
    static void fail(const char *s) {throw std::runtime_error(s);}
#include "dhcp.inc"
} lease;
unsigned client0 = 0;

bool service(const Bytes &p, Bytes &q)
{
    if (get(p,12) == 0x806 && get(p,20)==1 && p[41]==1) {
        ++arp;
        set(q,20,2);
        std::copy_n(&p[22],10,&q[32]);
        std::copy_n(mac,6,&q[22]);
        std::copy_n(&p[38],4,&q[28]);
        send(q);
        return true;
    }
    // This profile owns .1 only. The generic UDP test peer normally
    // answers for .2, which is the guest's lease in the DHCP profile.
    if (get(p,12)!=0x800 || p[14]!=0x45)
        return true;
    if (p[23]==17 && get(p,36)==67) {
        lease.packet = p;
        lease.answerDHCP();
        if (!lease.reply.empty()) send(lease.reply);
        lease.reply.clear();
        return true;
    }
    if (p[33]!=1) return true;
    unsigned n=get(p,16);
    if (n<28 || n+14>p.size() || sum(&p[14],20))
        throw std::runtime_error("service IP header");
    std::copy_n(&p[26],4,&q[30]);
    std::copy_n(&p[30],4,&q[26]);
    if (p[23]==1 && p[34]==8) {
        if (sum(&p[34],n-20)) throw std::runtime_error("ICMP request");
        ++icmp;
        q[34]=0;set(q,36,0);set(q,36,sum(&q[34],n-20));
        send(q);
        return true;
    }
    if (p[23]!=6 || n<40 || get(p,36)!=7006) return true;
    auto tcp_sum = [&](const Bytes &b,unsigned len) {
        Bytes data(b.begin()+26,b.begin()+34);
        data.insert(data.end(),{0,6,0,0});
        set(data,10,len-20);
        data.insert(data.end(),b.begin()+34,b.begin()+14+len);
        return sum(data.data(),data.size());
    };
    unsigned off=20+4*(p[46]>>4);
    if (off<40 || n<off || tcp_sum(p,n)) throw std::runtime_error("TCP request");
    unsigned len=n-off, syn=p[47]&2, fin=p[47]&1;
    if (!len && !syn && !fin) return true;
    unsigned ack=(get(p,38)<<16 | get(p,40))+len+!!syn+fin;
    // ACK can lag a full window. Echo each byte at the corresponding
    // offset from our SYN, including when the guest retransmits a segment.
    const unsigned client = (unsigned(get(p,38))<<16) | get(p,40);
    if (syn) client0=client;
    unsigned seq=1234u+(client-client0);
    q.resize(54);
    q.insert(q.end(),p.begin()+14+off,p.begin()+14+n);
    set(q,16,40+len);set(q,24,0);set(q,24,sum(&q[14],20));
    set(q,34,7006);set(q,36,get(p,34));
    set(q,38,seq>>16);set(q,40,seq);set(q,42,ack>>16);set(q,44,ack);
    q[46]=0x50;q[47]=16|syn|fin|(len?8:0);
    set(q,48,16384);set(q,50,0);set(q,50,tcp_sum(q,40+len));
    trace << "TCP echo " << len << std::endl;
    send(q);
    return true;
}

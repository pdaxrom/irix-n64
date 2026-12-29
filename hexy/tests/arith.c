/* Native reference for the O32 software doubleword routines. */
#include <assert.h>
#include <stdio.h>
#include <limits.h>
#define HOST_TEST
#include "../ip63/arith.c"

static U next(void)
{
    static U x = 0xa24f58a22ac8c9e5ULL;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    return x * 0x2545f4914f6cdd1dULL;
}
static void check(U a, U b)
{
    U low;
    unsigned __int128 prod = (unsigned __int128)a * b;
    assert(mul64(a,b,&low) == (U)(prod>>64));
    assert(low == (U)prod && __ll_mul(a,b)==low);
    assert(__ll_lshift(a,b)==(a<<(b&63)));
    assert(__ull_rshift(a,b)==(a>>(b&63)));
    assert(__ll_rshift(a,b)==((S)a>>(b&63)));
    if (!b) return;
    assert(__ull_div(a,b)==a/b && __ull_rem(a,b)==a%b);
    if ((S)a==LLONG_MIN && (S)b==-1) return;
    assert(__ll_div(a,b)==(S)a/(S)b && __ll_rem(a,b)==(S)a%(S)b);
}
int main(void)
{
    for (int n=0;n<64;n++) {
        U x=1ULL<<n;
        for(int k=0;k<64;k++) {
            U y=1ULL<<k;
            check(x,y);
            check(x-1,y+1);
            check(-x,y);
            check(-x,-y);
        }
    }
    for (int i=0;i<100000;i++) {
        U a=next(), b=next();
        check(a,b);
        check(a,b>>(i&63));
    }
    puts("IP63 arithmetic PASS (216384 pairs)");
}

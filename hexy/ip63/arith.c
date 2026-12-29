/* O32 IDO helpers. Compile independently with GCC for its 32-bit
 * lowering of doubleword operations. No libgcc or floating point. */
typedef unsigned long long U;
typedef long long S;
typedef unsigned W;
U __ll_mul(U a,U b) { return a*b; }
U __ll_lshift(U a,U b) { return a << (b&63); }
U __ull_rshift(U a,U b) { return a >> (b&63); }
S __ll_rshift(S a,U b) { return a >> (b&63); }

U mul64(U a,U b,U *low)
{
    U p = (U)(W)a * (W)b;
    U q = (a>>32) * (W)b + (p>>32);
    U r = (U)(W)a * (b>>32) + (W)q;
    *low = r<<32 | (W)p;
    return (a>>32)*(b>>32) + (q>>32) + (r>>32);
}
static U divide(U a,U b,int remainder)
{
    U q=0, bit=1;
    if (!b) __builtin_trap();
    while (b<a && !(b>>63)) { b<<=1; bit<<=1; }
    do {
        if (a>=b) { a-=b; q|=bit; }
        b>>=1;
        bit>>=1;
    } while (bit);
    return remainder?a:q;
}
U __ull_div(U a,U b) { return divide(a,b,0); }
U __ull_rem(U a,U b) { return divide(a,b,1); }
static U magnitude(S a) { return a<0?-(U)a:(U)a; }
S __ll_div(S a,S b)
{
    U q=divide(magnitude(a),magnitude(b),0);
    return (a^b)<0?-q:q;
}
S __ll_rem(S a,S b)
{
    U r=divide(magnitude(a),magnitude(b),1);
    return a<0?-r:r;
}

#ifndef HOST_TEST
/* A single CPU, aligned resident kernel RAM only. Preserve EXL and
 * interrupt masks. The compiler barriers enclose both halves. */
static inline W enter(void)
{
    W sr, off;
    __asm__ volatile("mfc0 %0,$12\n\tnop":"=r"(sr));
    off=sr&~1u;
    __asm__ volatile("mtc0 %0,$12\n\tnop\n\tnop\n\tnop"::"r"(off):"memory");
    return sr;
}
static inline void leave(W sr)
{
    __asm__ volatile("sync\n\tmtc0 %0,$12\n\tnop\n\tnop\n\tnop"::"r"(sr):"memory");
}
U atomicAddUint64(volatile U *p, U value)
{
    W sr=enter();
    U v=*p+value;
    *p=v;
    leave(sr);
    return v;
}
U atomicAddInt64(volatile U *, U) __attribute__((alias("atomicAddUint64")));
U swap_int64(volatile U *p,U value)
{
    W sr=enter();
    U v=*p;
    *p=value;
    leave(sr);
    return v;
}
int compare_and_swap_int64(volatile U *p,U expected,U value)
{
    W sr=enter();
    int ok=*p==expected;
    if (ok) *p=value;
    leave(sr);
    return ok;
}
#endif

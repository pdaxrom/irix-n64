/* Host-only view of the o32 kernel, decoded by the genassym tool. */
#include <sys/types.h>
#include <ksys/as.h>
#include <os/as/pmap.h>
#include <sys/pda.h>
#include <sys/proc.h>
#include <sys/uthread.h>
#include <os/proc/pproc_private.h>

#define FIELD(name, type, field) { "RSS_" #name, (unsigned)&((type *)0)->field, 16 }
struct { char *name; unsigned value, format; } addrs[] = {
    FIELD(CURRENT, pda_t, p_curuthread),
    FIELD(PROC, uthread_t, ut_proc),
    FIELD(PID, proc_t, p_pid),
    FIELD(PPID, proc_t, p_ppid),
    FIELD(COMM, proc_t, p_comm),
    FIELD(VAS, uthread_t, ut_asid.as_obj),
    FIELD(PPAS, uthread_t, ut_asid.as_pasid),
    FIELD(BHV, vas_t, vas_bhvh.bh_first),
    FIELD(PAS, bhv_desc_t, bd_pdata),
    FIELD(SHARED, pas_t, pas_pregions.avl_firstino),
    FIELD(PRIVATE, ppas_t, ppas_pregions.avl_firstino),
    FIELD(NEXT, preg_t, p_avlnode.avl_nextino),
    FIELD(REG, preg_t, p_reg),
    FIELD(FLAGS, reg_t, r_flags),
    FIELD(NVALID, preg_t, p_nvalid),
    FIELD(START, preg_t, p_regva),
    FIELD(LENGTH, preg_t, p_pglen),
    FIELD(PMAP, preg_t, p_pmap),
    FIELD(SEGMENTS, pmap_t, pmap_ptr),
    { "RSS_PHYS", RG_PHYS, 16 },
    { "RSS_VALID", PG_SV, 16 },
    { "RSS_ADDR", PG_ADDR, 16 },
    { "RSS_SHIFT", PTE_PFNSHFT, 10 },
    { "DONTCARE", 0, -1 }
};

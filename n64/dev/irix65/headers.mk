# Public interfaces and the kernel types used by IP64 monitoring tools.
HEADERS := $(addprefix arpa/,ftp.h inet.h nameser.h telnet.h)
HEADERS += internal/sgimacros.h internal/stdarg_core.h internal/wctype_core.h
# devopts hides the double return type of remainder() from the IDO o32
# frontend. Use the matching IRIX 6.5 declarations for the math library.
CC_HDR := $(filter-out math svr4_math,$(CC_HDR))
HEADERS += math.h svr4_math.h internal/math_core.h
HEADERS += ar.h diskinfo.h gssapi/gssapi.h mountinfo.h regexpr.h sat.h
HEADERS += asm.h assert.h bstring.h cap_net.h capability.h clearance.h crypt.h ctype.h \
    curses.h deflt.h dirent.h diskinvent.h dlfcn.h errno.h fcntl.h fmtmsg.h fnmatch.h ftw.h \
    getopt.h getwidth.h glob.h grp.h iconv.h invent.h langinfo.h libgen.h libw.h limits.h \
    locale.h locale_attr.h malloc.h memory.h mls.h mntent.h netdb.h nl_types.h nlist.h paths.h \
    pfmt.h poll.h proj.h pwd.h re_comp.h regdef.h regex.h resolv.h sched.h search.h setjmp.h \
    sgi_nl.h sgtty.h shadow.h siginfo.h signal.h standards.h stddef.h stdio.h stdlib.h \
    string.h strings.h stropts.h sys.s sysexits.h syslog.h tar.h task.h term.h termio.h \
    termios.h time.h tzfile.h ucontext.h ulimit.h ulocks.h unctrl.h unistd.h ustat.h utime.h \
    utmp.h utmpx.h wait.h wchar.h wctype.h widec.h wordexp.h
HEADERS += $(addprefix ksys/,behavior.h)
HEADERS += $(addprefix net/,if.h if_arp.h if_dl.h if_sec.h if_types.h radix.h raw.h route.h \
    soioctl.h)
HEADERS += $(addprefix netinet/,icmp_var.h if_ether.h igmp.h igmp_var.h in.h in_pcb.h \
    in_systm.h in_var.h ip.h ip_icmp.h ip_mroute.h ip_var.h tcp.h tcp_debug.h tcp_fsm.h \
    tcp_seq.h tcp_timer.h tcp_var.h tcpip.h udp.h udp_var.h)
HEADERS += $(addprefix netns/,idp.h idp_var.h ns.h ns_error.h ns_pcb.h sp.h spidp.h \
    spp_debug.h spp_timer.h spp_var.h)
HEADERS += $(addprefix protocols/,timed.h)
HEADERS += $(addprefix rpc/,auth.h auth_des.h auth_unix.h clnt.h clnt_soc.h rpc.h rpc_com.h \
    rpc_msg.h rpcsec_gss.h svc.h svc_auth.h svc_mt.h types.h xdr.h)
HEADERS += $(addprefix sys/fs/,efs_fs.h efs_ino.h efs_sb.h nfs.h xfs_fsops.h xfs_itable.h)
HEADERS += $(addprefix sys/,acct.h acl.h mount.h mtio.h sat.h tpsc.h uadmin.h uuid.h)
HEADERS += $(addprefix sys/EVEREST/,IP19.h addrs.h diagval_strs.i evaddrmacros.h evconfig.h evdiag.h \
    everest.h evmp.h io4.h mc3.h)
HEADERS += $(addprefix sys/,R10k.h asm.h atomic_ops.h attributes.h bsd_types.h buf.h \
    capability.h cdefs.h ckpt.h conf.h cpumask.h debug.h dirent.h dmamap.h driver.h dvh.h \
    edt.h endian.h errno.h euc.h extacct.h fault.h fcntl.h fddi.h file.h filio.h fpregdef.h \
    fsid.h fstyp.h hashing.h hwgraph.h if_ep.h if_xpi.h immu.h invent.h iobus.h ioccom.h \
    ioctl.h iograph.h ipc.h kabi.h llc.h loaddrs.h mac.h mac_label.h mapped_kernel.h mbuf.h \
    mips_addrspace.h mkdev.h mman.h mon.h msg.h nodemask.h par.h param.h pda.h pio.h poll.h \
    prctl.h proc.h procset.h protosw.h pthread.h ptimers.h regdef.h repl_vnode.h resource.h \
    rtmon.h sched.h schedctl.h scsi.h select.h sem.h sema.h sgigsc.h shm.h sigevent.h \
    siginfo.h signal.h so_dac.h socket.h socketvar.h sockio.h stat.h statfs.h statvfs.h \
    stermio.h stream.h strmdep.h stropts.h strstat.h swap.h syscall.h sysctl.h sysget.h \
    sysinfo.h syslog.h sysmacros.h sysmp.h syssgi.h systeminfo.h tcpipstats.h termio.h \
    termios.h tfp.h time.h timeb.h times.h timespec.h ttychars.h ttydev.h types.h ucontext.h \
    uio.h ulimit.h un.h unistd.h unpcb.h ustat.h utime.h utsname.h var.h vfs.h vnode.h \
    vsocket.h wait.h wr_eventP.h)

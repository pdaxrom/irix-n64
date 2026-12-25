# o32 shared C library, from the leaf Makefiles under irix/lib/libc/src.
# Omit the ABI-only, nonshared, nomp, n32 and 64-bit variants.
# The runtime linker supplies _rld_new_interface.

LIBC_SRC += $(addprefix aio/,\
    aio.c ainit.c asuspend.c acancel.c aread.c awrite.c aerror.c areturn.c lio.c afsync.c \
    ahold.c old_aio.c old_ainit.c old_asuspend.c old_acancel.c old_aread.c old_awrite.c \
    old_aerror.c old_areturn.c old_lio.c ainit64.c asuspend64.c acancel64.c aread64.c \
    awrite64.c aerror64.c areturn64.c lio64.c afsync64.c ahold64.c)

LIBC_SRC += $(addprefix gen/,\
    abort.c atexit.c assert.c bsearch.c calloc.c clock.c closedir.c crypt.c crypt_data.c \
    cuexit.c ctime.c fattach.c fdetach.c ffs.c fnmatch.c ftime.c ftok.c ftw.c getcwd.c \
    getdate.c getdate_gd.c getenv.c getlogin.c getopt.c getsubopt.c getwd.c glob.c \
    hsearch.c initgroups.c insque.c isastream.c iswctype.c lfind.c lsearch.c getpty.c \
    malloc.c memalign.c mkfifo.c mpconf.c ndbm.c nftw.c opendir.c opt_data.c perror.c \
    putenv.c qsort.c rand.c random.c readdir.c realpath.c remove.c rewinddir.c regex.c \
    regcomp.c regerror.c regexec.c regfree.c _locutils.c seekdir.c sleep.c strptime.c \
    syslog.c sysconf.c tell.c telldir.c tfind.c time_gdata.c time_comm.c trwctype.c \
    tsearch.c valloc.c wcsxfrm.c wctypefuncs.c wordexp.c ualarm.c usleep.c utimes.c \
    values-Xt.c _xftw.c xpg4_data.c ABIinfo.c atcpr.c BSDclosedir.c BSDinitgroups.c \
    BSDopendir.c BSDreaddir.c BSDscandir.c BSDseekdir.c BSDtelldir.c afsauth.c argvtostr.c \
    bit.c cfree.c cftime.c daemonize.c dbm.c devname.c dial.c di_aux.c eic.c errlst.c \
    exportent.c getabi.c _getcwd.c getprent.c getdate_data.c gethz.c getinvent.c \
    getlvent.c getpw.c getut.c getutx.c ia_audit.c import_def.c irixerror.c issubdir.c \
    lckpwdf.c mkdev.c mntent.c module_info.c new_list.c oserror.c satvwrite.c scandir.c \
    scaninvent.c ssdiloader.c strtoargv.c str2id.c stubfpeexit.c stubfpestart.c \
    stubmpcexit.c stubprofexit.c sysid.c telldir64.c seekdir64.c time_data.c uuid.c \
    stubmpexit.c ftw64.c nftw64.c readdir64.c _xftw64.c scandir64.c ndbm64.c dbm64.c \
    tell64.c)

LIBC_SRC += $(addprefix iconv/,\
    mbwc_wrap.s iconv.c stdlib.c nonshrtab.c)

LIBC_SRC += $(addprefix inet/,\
    inet_addr.c inet_lnaof.c inet_makeaddr.c inet_netof.c inet_network.c inet_ntoa.c \
    inet_ntop.c inet_pton.c nsap_addr.c)

LIBC_SRC += $(addprefix locale/,\
    _ctype.c _loc_data.c catclose.c catgets.c catopen.c colldata.c ctypefcns.c fmtmsg.c \
    gtxt.c gettxt.c localeconv.c nl_langinfo.c pfmt_data.c setlabel.c setlocale.c \
    strfmon.c strftime.c strxfrm.c tolower.c toupper.c wcsftime.c _set_tab.c _locale.c \
    addsev.c cat_init.c catgetmsg.c catmsgfmt.c ctype_.c lfmt.c lfmt_log.c nl_error.c \
    nl_query.c nl_usage.c pfmt.c pfmt_print.c _shrd_data.c setchrclass.c sgi_dofmt.c \
    sgi_sfmtmsg.c sgi_ffmtmsg.c vpfmt.c vlfmt.c)

LIBC_SRC += $(addprefix math/,\
    a64l.c atof.c atoi.c atol.c dtoa.c drand48.c ecvt.c frexp.c fp_data.c gcvt.c \
    get_int_digits.c ilogb.c l64a.c llabsdiv.c mixed_dtoa.c nextafter.c scalb.c strtod.c \
    strtol.c strtoll.c strtoul.c swab.c tenscalec.c llbit.c lldiv.c llshift.c fpclass.c \
    unordered.c atod.c l3.c ltoa.c modff.c abs.s div.s isnand.s labs.s ldexp.s ldiv.s \
    logb.s modf.s llcvt.s lldivrem.s lldivremi.s llmul.s dwmultu.s finite.s fp_class.s \
    fpgetmask.s fpgetrnd.s fpgetsticky.s fpsetmask.s fpsetrnd.s fpsetsticky.s fp_control.s \
    isnanf.s __infinity.s _infinity.s fabs.s sqrt.s)

LIBC_SRC += $(addprefix mdbm/,\
    hash.c mdbm.c mdbm_util.c)

LIBC_SRC += $(addprefix mls/,\
    acl_posix.c cap_acquire.c cap_env.c cap_posix.c getcapabilitybyname.c mac_cleared.c \
    mac_dup.c mac_label.c mac_lbldevs.c mac_posix.c mac_util.c sat_call.c sat_event.c \
    sat_filehdr.c sat_record.c sgi_eag_mount.c)

LIBC_SRC += $(addprefix mp/,\
    usinit.c usconfig.c ulocks.c usemas.c amalloc.c semlibc.c mp_def.c sem_open.c \
    libmutexc.c taskcreate.c taskdes.c taskinit.c taskctl.c taskblock.c barrier.c m_lib.c \
    r4klocks.c usmalloc.c libcthread.c libcthreadinit.c mplib.c usflock.c ussystype.c \
    uscasarena.c pt.c r4k.s r4k_sem.s libmutexs.s compare.s)

LIBC_SRC += $(addprefix net/,\
    base64.c bindresvport.c herror.c hostreg.c htonl.c htons.c ntohl.c ntohs.c \
    getnetgrent.c linkaddr.c rcmd.c res_data.c res_comp.c res_debug.c res_init.c \
    res_mkquery.c res_query.c res_send.c rexec.c ruserpass.c sysctl.c)

LIBC_SRC += $(addprefix ns/,\
    ns_cache.c ns_ethers.c ns_group.c ns_hosts.c ns_list.c ns_lookup.c ns_netgroup.c \
    ns_networks.c ns_passwd.c ns_proto.c ns_rpc.c ns_services.c ns_shadow.c)

LIBC_SRC += $(addprefix print/,\
    doprnt.c dogrp.c fprintf.c inline_doprnt.c printf.c sprintf.c vfprintf.c vprintf.c \
    vsprintf.c snprintf.c vsnprintf.c)

LIBC_SRC += $(addprefix proc/,\
    execvp.c getgroups.c getpgid.c getpri.c getrusage.c getsid.c memcntl.c mlock.c \
    munlock.c setegid.c seteuid.c setgroups.c setpgid.c setsid.c uwait.c uwait3.c \
    uwaitpid.c waitid.c _wstat.c BSDgetgroups.c BSDsetgroups.c arsop.c blockproc.c \
    forkSCI.c getash.c getprid.c getspinfo.c mpin.c mlockall.c munlockall.c newarraysess.c \
    pcreate.c registerd_handles.c rexecvp.c setrgid.c setrlimitSCI.c setruid.c setash.c \
    setprid.c setspinfo.c sprofil.c waitsysSCI.c xpg4_setregid.c csu_tp.s execl.s execle.s \
    execlp.s execv.s execve.s execve_tp.s exit.s exit_tp.s fork.s fork_tp.s getegid.s \
    geteuid.s getuid.s getgid.s getpid.s getppid.s getrlimit.s profil.s setgid.s setpgrp.s \
    setregid.s setreuid.s setrlimit.s setuid.s _sprocmonstart.s BSDgetpgrp.s BSDsetpgrp.s \
    moncontrol.s pagelock.s pcreatel.s pcreatelp.s pcreateve_tp.s plock.s prctl.s \
    procblk.s rexecl.s rexecle.s rexeclp.s rexecv.s rexecve.s sproc.s sproc_tp.s waitsys.s \
    setrlimit64.s getrlimit64.s)

LIBC_SRC += $(addprefix rld/,\
    elfmap.c get_rld.c libdl.c libdl_tp.c missing_function.c rld_bridge.s \
    missing_function_trap.s)

LIBC_SRC += $(addprefix rpc/,\
    auth_none.c auth_unix.c authunix_prot.c clnt_generic.c clnt_perror.c clnt_raw.c \
    clnt_simple.c clnt_tcp.c clnt_udp.c get_myaddress.c mt_misc.c netname.c openchild.c \
    pmap_clnt.c pmap_getmaps.c pmap_getport.c pmap_prot.c pmap_prot2.c pmap_rmt.c \
    rpc_callmsg.c rpc_prot.c rpccommondata.c rpcdtablesize.c svc.c svc_auth.c \
    svc_auth_unix.c svc_lbl.c svc_raw.c svc_run.c svc_simple.c svc_tcp.c svc_udp.c xdr.c \
    xdr_array.c xdr_float.c xdr_mem.c xdr_rec.c xdr_reference.c xdr_stdio.c errorhandler.c)

LIBC_SRC += $(addprefix sesmgr/,\
    sesmgr_t6api.c sesmgr_t6net.c sgi_sesmgr.s)

LIBC_SRC += $(addprefix signal/,\
    BSDsignal.c killpg.c makectxt.c raise.c sigaction.c sigaltstack.c sigfillset.c \
    siglongjmp.c sigprocmask.c sigsetops.c sigsend.c sigstack.c usignal.c usigignore.c \
    usighold.c usigpause.c usigrelse.c usigset.c usiginterrupt.c BSDlongjmp.c \
    BSDsigpause.c checkmask.c psiginfo.c psignal.c sgi_altersigs.c sgi_dumpset.c \
    sgi_sigffset.c siginfolst.c sigflag.c siglist.c ssignal.c str2sig.c sigblock.c \
    sigpendingSCI.c sigpollSCI.c sigsetmask.c sigsuspendSCI.c sigvec.c ssig.c sigqueue.c \
    sigtimedwait.c sigwaitrt.c sigwaitinfo.c sigwait.c xpg4_sigaltstack.c getcontext.s \
    kill.s setlinkctxt.s setcontext.s setjmp.s sigsendset.s swapctxt.s sigsetjmp.s \
    sigpending.s sigsuspend.s BSDsetjmp.s ksigaction.s sigpoll.s sigtramp.s ksigqueue.s \
    ksigprocmask.s sigset.s)

LIBC_SRC += $(addprefix stdio/,\
    cuserid.c ctermid.c data.c datar.c sobuf.c sibuf.c clearerr.c _filbuf.c fileno.c \
    _flsbuf.c fdopen.c fgetc.c fgets.c fgetws.c feof.c ferror.c flush.c fopen.c fputc.c \
    fputs.c fputws.c fread.c fseek.c ftell.c fwrite.c fpos.c getc.c getchar.c getpass.c \
    gets.c getw.c mktemp.c mkstemp.c popen.c putc.c putchar.c puts.c putw.c rewind.c \
    scanf.c setbuf.c setvbuf.c system.c system_tp.c tempnam.c tmpfile.c tmpnam.c ungetc.c \
    fgetwc.c fputwc.c getwchar.c putwchar.c ungetwc.c _findbuf.c _wrtchk.c doscan.c \
    getws.c inline_doscan.c putws.c setbuffer.c fpos64.c fseek64.c ftell64.c)

LIBC_SRC += $(addprefix strings/,\
    blk_init.c _mf_wcs.c _mfutil.c confstr.c iconv_lib.c mbstowcs.c mbtowc.c memccpy.c \
    memchr.c strchr.c strcspn.c strcasecmp.c strdup.c strerror.c strncat.c strncmp.c \
    strncpy.c strpbrk.c strrchr.c strspn.c strstr.c strtok.c wcscoll.c wcstod.c wcstok.c \
    wcstol.c wcstoll.c wcstombs.c wcstoul.c wcstoull.c wcsstr.c wctomb.c wctype.c \
    wcwidth.c wsspn.c wstostr.c wscat.c wschr.c wscmp.c wscpy.c wscspn.c wslen.c wsncat.c \
    wsncmp.c wsncpy.c wspbrk.c wsrchr.c bcmp.s bzero.s bzero_fp.s index.s rindex.s \
    memcmp.s strcat.s strcmp.s strcpy.s strlen.s bcopy_fp.s bcopy.s)

LIBC_SRC += $(addprefix sys/,\
    dup2.c fstat.c gettimeday.c getdtabsz.c getpgsz.c lockf.c lstat.c msgsys.c pathconf.c \
    shmsys.c semsys.c stat.c arsctl.c BSDdup2.c BSDgettimeday.c BSDsettimeday.c chproj.c \
    clock_getres.c clock_gettime.c clock_settime.c flock.c getdtablehi.c mknod.c mac.c \
    mq_open.c pm.c psched.c quotactl.c reboot.c settimeday.c schedctl.c shm_open.c \
    shm_unlink.c sigevtop.c sysmp.c synch_cache.c xpg4_sockets.c acceptSCI.c closeSCI.c \
    connectSCI.c creatSCI.c dmiSCI.c fcntlSCI.c fsyncSCI.c getmsgSCI.c getpmsgSCI.c \
    ioctlSCI.c msyncSCI.c nanosleepSCI.c openSCI.c pauseSCI.c pollSCI.c preadSCI.c \
    psema_cntlSCI.c putmsgSCI.c putpmsgSCI.c pwriteSCI.c readSCI.c readvSCI.c recvSCI.c \
    recvfromSCI.c recvmsgSCI.c sched_yieldSCI.c selectSCI.c sendSCI.c sendmsgSCI.c \
    sendtoSCI.c sginapSCI.c syscallSCI.c usync_cntlSCI.c writeSCI.c writevSCI.c \
    xpg4_select.c fstat64.c lstat64.c stat64.c access.s acct.s alarm.s chdir.s cerror.s \
    chmod.s chown.s chroot.s close.s creat.s dup.s fchdir.s fchmod.s fchown.s fcntl.s \
    fxstat.s fstatvfs.s fsync.s ftruncate.s gethostid.s getitimer.s getmsg.s getpmsg.s \
    ioctl.s lchown.s lxstat.s link.s lseek.s mkdir.s mmap.s mount.s mprotect.s msync.s \
    munmap.s nice.s nuname.s open.s pause.s pipe.s poll.s ptrace.s putmsg.s putpmsg.s \
    read.s readlink.s readv.s rename.s rmdir.s sbrk.s select.s setitimer.s statvfs.s \
    stime.s symlink.s sync.s sysinfo.s time.s times.s truncate.s ulimit.s umask.s umount.s \
    uname.s unlink.s utime.s write.s writev.s xmknod.s xstat.s BSD_getime.s accept.s \
    adjtime.s async_d.s attributes.s bind.s cachectl.s cacheflush.s connect.s dmi.s \
    exportfs.s fdatasync.s fstatfs.s getdomnm.s getfh.s gethostnm.s getdents.s \
    getmountid.s getpeernm.s getsocknm.s getsockopt.s linkfollow.s listen.s madvise.s \
    nanosleep.s nfssvc.s ngetdents.s pread.s priocntl.s psema_cntl.s pwrite.s recv.s \
    recvmsg.s recvfrom.s sched_getparam.s sched_getscheduler.s sched_rr_get_interval.s \
    sched_setparam.s sched_setscheduler.s sched_yield.s sysfs.s syscall.s statfs.s send.s \
    sendmsg.s sendto.s setdomnm.s sethostid.s sethostnm.s setsockopt.s sgikopt.s sginap.s \
    shutdown.s socket.s socketpair.s swapctl.s sysget.s sysmips.s syssgi.s uadmin.s \
    ustat.s usync_cntl.s utssys.s vhangup.s xpg4_recvmsg.s getdents64.s ngetdents64.s \
    cerror64.s fstatvfs64.s ftruncate64.s lseek64.s mmap64.s statvfs64.s truncate64.s)

LIBC_SRC += $(addprefix term/,\
    cfgetispeed.c cfgetospeed.c cfsetispeed.c cfsetospeed.c isatty.c tcdrain.c tcflow.c \
    tcflush.c tcgetattr.c tcgetpgrp.c tcgetsid.c tcsendbreak.c tcsetattr.c tcsetpgrp.c \
    ttyname.c ttyslot.c new_cfgetispeed.c new_cfgetospeed.c new_cfsetispeed.c \
    new_cfsetospeed.c new_tcgetattr.c new_tcsetattr.c)

LIBC_SRC += $(addprefix timers/,\
    timers.c timer_settime.s timer_gettime.s timer_create.s timer_getoverrun.s \
    timer_delete.s)

LIBC_SRC += $(addprefix yp/,\
    yp_all.c yp_bind.c yp_enum.c yp_master.c yp_match.c yp_order.c yperr_string.c \
    ypprot_err.c ypv1_xdr.c ypxdr.c ypmaint_xdr.c yp_update.c ypupdate_xdr.c)

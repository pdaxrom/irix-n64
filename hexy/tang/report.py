"""Extract boot transcripts and cross-check actual IP63 UART evidence."""
import json
import re
import sys
from pathlib import Path

root=Path("out/ip63/tang11")

def require(ok,why):
    if not ok:
        raise ValueError(why)

def lease(text):
    ack=re.findall(r"^DHCPACK ([\d.]+) mask ([\d.]+)",text,re.M)
    require(len(ack)==1 and text.count("DHCPACK ")==1,"expected one DHCPACK per boot")
    require("inet "+ack[0][0]+" netmask" in text,"address differs from lease")
    return ack[0]

def multi(d):
    # HG log ends at the UART prompt. Local display and PS/2 echo need
    # independent observation on the board, not a second UART prompt.
    status=(d/"status.txt").read_text()
    for addr in ("00020000","00f00000"):
        require(f"PASS: segment {addr} image CRC and BSS CRC" in status,addr)
    require("PASS: entry acknowledged 80f00000" in status and
            "PASS: console login:" in status,"HG entry or login")
    text=(d/"console.bin").read_bytes().replace(b"\r",b"").decode("latin1")
    check_multi(d,text,"HG")

def multi_sd(d,version="12281624"):
    # A RAM stub can print sd0p20:/unix too. Require the BIOS EFS loader,
    # the actual GO handoff and the exact volatile console commands.
    events=[json.loads(x) for x in (d/"events.jsonl").read_text().splitlines()]
    tx=[ev[3] for ev in events if ev[1]=="tx"]
    commands="select sd0p20:/unix\rsetenv kernname=/unix\rsetenv initstate=2\rsetenv rootrw=0\rprintenv\rboot\r"
    dual=version in ("12291505","12292043")
    expected=("\x7fc" if dual else "C")+commands
    require("".join(tx)==expected,"unexpected BIOS commands")
    raw=(d/"rx.bin").read_bytes().replace(b"\r",b"").decode("latin1")
    bios,go,text=raw.partition("HexyCore GO sd0p20:/unix")
    screen=re.sub(r"\x1b\[[?0-9;]*[A-Za-z]","",bios)
    require(go and "EFS sd0p20:/unix" in screen and "Starting image" in screen,
            "missing EFS handoff")
    if dual:
        require(re.search(r"HexyCore BIOS\s*/\s*LE.*EFS sd0p20:/unix.*ELF.*AUTO BE",screen,re.S),
                "missing automatic LE to BE switch")
        require(text.count("te0: RX DMA 64 x 2048")==1 and "DMA stopped" not in text,
                "missing RX DMA or DMA fault")
    require("IP63 HexyCore O32 BE" in text and "IP63 EARLY PASS" in text and
            f"IP63_O32 IP63 Version {version} System V" in text,"unexpected SD kernel")
    require("SD retry" not in text and "HexyCore ROM" not in text,"SD retry or reset")
    check_multi(d,text,"BIOS EFS sd0p20:/unix")
    (d/"console.txt").write_text(go+text)

def check_multi(d,text,source):
    version=re.findall(r"IP63_O32 IP63 Version (\d+) System V",text)
    require(len(version)==1,"expected one IP63 boot")
    for marker in ("sd0p20:/unix\nkernname=/unix\ninitstate=2\nrootrw=0\n",
                   "IP63 sd0p20 2097152 sectors read-only","EFS root mounted read-only",
                   "HX IRQ mask 7c00","IP63 PS/2 keyboard ready, attempt ",
                   "IP63 /var EFS limit=2048 KiB","IRIX PID 1: starting icode",
                   "te0: flags=","IRIS console login:"):
        require(text.count(marker)==1,marker)
    for bad in ("PANIC:", "panic:", "FAULT vector", "SD read failed", "IP63 strategy block",
                "Segmentation fault", "Bus error", "Entering Single User Mode"):
        require(bad not in text,bad)
    print("PASS",d.name,version[0],source,"p20 ro, IRQ 7c00, PID 1, te0 DHCP",*lease(text),"UART login")

def network(d,text):
    ack=lease(text)
    require("\ndhcp=0\n" in text and " speed 100 " in text,"DHCP exit or link speed")
    good="3 packets transmitted, 3 packets received, 0.0% packet loss"
    require(good in text,"ICMP")
    require("UDP echo 12/12 PASS 37 1472\nTANG PASS" in text,"IRIX UDP echo")
    host=(root/(d.name+"-udp.log")).read_text()
    require(ack[0] in host.splitlines()[0].split() and
            host.endswith("PASS UDP payloads 12/12\n"),"host UDP response")
    require(" speed 0 " in text.rpartition("ifconfig te0 down")[2] and
            "ifconfig te0 down" in text,"administrative down")
    print("PASS te0 DHCP",*ack,"100 Mbit/s, ICMP, UDP both ends, administrative down")
    if d.name.endswith("sd3"):
        before,sep,after=text.rpartition("\nPHY-END\n")
        require(sep and good in before and good in after,"ping before and after monitoring")
        phase=before.split("# for i in ",1)[-1]
        if re.search(r"speed 100 .*?<UP,BROADCAST,MULTICAST,IPALIAS>.*?speed 0 "
                     r".*?<UP,BROADCAST,RUNNING,MULTICAST,IPALIAS>.*?speed 100 ",
                     phase,re.S):
            require("UDP echo 12/12 PASS" in after,"no UDP after recovery")
            print("PASS PHY 100 -> 0 -> 100 with interface up, ICMP and UDP after recovery")
        else:
            print("INCOMPLETE physical cable pull in this boot")
            prior=(root/"sd3"/"console.txt").read_text()
            require(re.search(r"speed 100 .*?<UP,BROADCAST,MULTICAST,IPALIAS>.*?speed 0 "
                              r".*?<UP,BROADCAST,RUNNING,MULTICAST,IPALIAS>.*?speed 100 ",
                              prior,re.S) and good in prior.partition("\nPHY-END\n")[2],
                    "missing physical link evidence on previous kernel")
            print("PASS physical link recovery with ICMP on prior build 12280916 only")
        if "ifconfig te0 up;" in after:
            admin=after.split("ifconfig te0 up;",1)[1]
            require(re.search(r"speed 0 .*?speed 100 .*?0\.0% packet loss.*?UDP echo 12/12 PASS"
                              r".*?speed 0 ",admin,re.S),"administrative down/up and network tests")
            require("PASS UDP payloads 12/12" in (root/(d.name+"-up-udp.log")).read_text(),
                    "second host UDP response")
            print("PASS administrative down/up, ICMP, UDP, interface off")

def physical(text,tx):
    require("\nRAM-CLEAN\n" in text,"RAM not fresh")
    run=text.rsplit("# ./io; echo io=$?",1)[-1]
    for bits,frames in ((8,8192),(16,4096)):
        require(f"BLIT {bits} PASS\n" in run and re.search(
                rf"PCM bits={bits} Hz=8000 frames={frames} irq=[1-9]\d* under=0\n",run),
                f"video and audio {bits}")
    events=re.search(r"PS2 key events (\d+) A down/up (\d+)/(\d+) mouse moves (\d+) cursor (\d+),(\d+)",run)
    require(events and all(int(n)>0 for n in events.groups()[:4]) and
            "TANG PASS\nio=0\n" in run and "\nrelease=0\n" in text,"physical input and fb release")
    require("\x03" in tx and "\x04" in tx and "IP63-CAT\nIP63-CAT\n" in text and
            "\nTTY-OK\n" in text,"terminal controls")
    print("PASS BLIT and PCM 8/16, fb release, Ctrl-C/D,",events.group())

def validate(d):
    revised=d.name.startswith("k2-")
    boot=d.name[3:] if revised else d.name
    version="12280958" if revised else "12280916"
    raw=(d/"rx.bin").read_bytes()
    go=b"HexyCore GO sd0p20:/unix"
    require(go in raw,"BIOS hand-off")
    data=raw[raw.index(go):].split(b"HexyCore ROM 0001")[0].replace(b"\r",b"")
    text=data.decode("latin1")
    (d/"console.txt").write_text(text)
    tx=[json.loads(line) for line in (d/"events.jsonl").read_text().splitlines()]
    tx=[item[3] for item in tx if item[1]=="tx"]
    require(tx[:6]==["C","select sd0p20:/unix\r","setenv kernname=/unix\r",
                     "setenv initstate=s\r","printenv\r","boot\r"],"unexpected BIOS input")
    require(not any("saveenv" in v for v in tx),"BIOS write request")
    for marker in ["IP63 HexyCore O32 BE","kernname=/unix","initstate=s","IP63 EARLY PASS",
                   f"6.5-IP63_O32 IP63 Version {version}","IP63 sd0p20 2097152 sectors read-only",
                   "EFS root mounted read-only","IP63 /var EFS limit=2048 KiB",
                   "IRIX PID 1: starting icode","INIT: SINGLE USER MODE","Entering Single User Mode",
                   "# uname -","HX EROFS RAM PASS","HX CHECK PASS"]:
        require(marker in text,marker)
    for bad in ("PANIC:", "panic:", "FAULT vector", "SD read failed", "IP63 strategy block",
                "Unknown type", "Segmentation fault", "Bus error", "HX CHECK FAIL"):
        require(bad not in text,bad)
    require(text.count("HX DMA ")==4 and "HX IRQ mask 7c00" in text,"DMA buffers or IRQ mask")
    require(not re.search(r" (?:under|lost) (?!0/0\b)",text),"DMA underflow or input queue loss")
    # The PS/2 decoder counts a rejected packet (including mouse movement
    # overflow) separately from dropped events in the software queue.
    samples=re.findall(r"^HX IRQ \d+ \d+ (\d+) (\d+) .* bad (\d+)/(\d+) lost ",text,re.M)
    require(samples,"no input counters")
    for index,device in enumerate(("keyboard","mouse")):
        first=next((s for s in samples if int(s[index+2])),None)
        if first:
            last=samples[-1]
            print("WARNING", device, "bad=",last[index+2],"IRQ since first warning",
                  int(last[index])-int(first[index]))
            require(first[index+2]==last[index+2] and int(last[index])>int(first[index]),
                    device+" errors increased or no follow-up input")
    retries=re.findall(r"IP63 SD retry (\d+) block (\d+) status (\d+)",text)
    require(all(status=="0" for _,_,status in retries), "irrecoverable retry")
    print(d.name,"PASS IRIX shell on p20, recovered reads",retries)
    if revised:
        require(not retries, "unexpected retry with revised driver")
        require(all(code=="0" for code in re.findall(r"IP63 SD late RX \d+ block \d+ status (\d+)",text)),
                "failed delayed transfer")
    if boot=="sd1":
        for marker in (f"IRIX IRIS 6.5-IP63_O32 {version} IP63", "Root sd0p20, EFS read-only",
                    "124735488 sectors","RTL8201F","PS/2 Keyboard","PS/2 Mouse","UART 115200",
                    "Palette RGB666, Blitter DMA, cursor 32x32","16-bit DAC","COP1 FR=0",
                    "Main memory size: 128 Mbytes","\nte0=0\nte1=1","\nTIMER-OK\n","\nIP63\n"):
            require(marker in text,marker)
        t=[int(m)*60+int(s) for m,s in re.findall(r"00:(\d\d):(\d\d) GMT",text)]
        require(len(t)==2 and 95<=t[1]-t[0]<110,"timer")
        print("PASS time across Count period",t[1]-t[0],"seconds, hinv and filters")
    if boot=="sd2" or boot=="sd3" and "INVENT 16" in text:
        model=Path("out/ip63/peripherals/rc4/local/inventory.txt")
        expected=model.read_text().replace("2 163 2 0 100000","2 163 20 0 76f5000")
        records=re.findall(r"^INV (.*)$",text,re.M)
        require(len(records)>=16 and len(records)%16==0,"inventory count")
        for i in range(0,len(records),16):
            require(sorted(records[i:i+16])==sorted(expected.splitlines()),"inventory properties")
        (d/"inventory.txt").write_text("\n".join(records[:16])+"\n")
        print("PASS getinvent and SGI_INV_READ, 16 records with physical p20 and SD capacity")
    if boot=="sd3" or boot=="sd2" and not revised:
        network(d,text)
    if boot=="sd2":
        physical(text,tx)
    if boot=="sd3":
        require("\nIP63-IDO-OK\nido=0\n" in text,"native IDO")
        if revised:
            require("\n3563044205 1795164 /unix\n" in text,"cksum of installed K2")
        tail=text.split("\nido=0\n")[-1]
        require("\nIP63\n" in "\n"+tail and "Root sd0p20" in tail,"uname, hinv after IDO")
        print("PASS native IDO, uname and hinv")

if sys.argv[1:]==["--power-sd"]:
    folder=root/"power-sd"
    for name,command,level in (("boot1","reboot",6),("boot2","halt",0)):
        multi_sd(folder/name,"12292043")
        check=(folder/(command+".check")).read_text()
        require("IRIX IRIS 6.5-IP63_O32 12292043 IP63" in check and
                "/dev/ttyd1" in check and "run-level 2" in check, "multi-user login")
        if command=="reboot":
            require(re.search(r"3341476278\s+1815388\s+/unix",check), "installed cksum")
        log=(folder/(command+".uart")).read_bytes()
        markers=["/etc/"+command,"Shutdown started.",f"New run level: {level}"]
        if command=="reboot":
            markers+=["IP63 restarting through ROM","HexyCore ROM 0001","SD STAGE1 p1 HEXYLE.BIN","Press DEL"]
        else:
            markers+=["IP63 halted. Press Reset to restart."]
            require(b"HexyCore ROM" not in log, "unexpected restart after halt")
        for bad in (b"PANIC:", b"cannot drain RX DMA", b"SD retry", b"FAULT vector"):
            require(bad not in log, bad)
        for marker in markers:
            _,found,log=log.partition(marker.encode())
            require(found,marker)
        print("PASS",command,"run-level 2 to",level)
elif sys.argv[1:]==["--dma-sd"]:
    multi_sd(root/"dma-sd/boot","12291505")
elif sys.argv[1:]==["--te0-sd"]:
    multi_sd(root/"te0-sd/boot","12290018")
elif sys.argv[1:2] in (["--multi"],["--multi-sd"]):
    require(len(sys.argv)>2,"provide multi-user log directories")
    for tag in sys.argv[2:]:
        (multi_sd if sys.argv[1]=="--multi-sd" else multi)(root/tag)
else:
    for tag in sys.argv[1:]:
        validate(root/tag)

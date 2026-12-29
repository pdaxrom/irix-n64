uname -m
hinv -v
ifconfig te0 192.0.2.1 netmask 255.255.255.0 up
ifconfig te0
ping -n -c 1 192.0.2.2
date
hxcheck stress
date
hxcheck stat
ifconfig te0 down
hinv -v
uname -m
echo HX-"MIXED"-OK

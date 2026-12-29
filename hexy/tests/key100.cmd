uname -m
hinv -v
hinv -c processor
hinv -c bus
hinv -c iobd
hinv -c misc
hinv -t ethernet
hxcheck keyboard
stty intr '^C' eof '^D'
sleep 60
echo HX-"INT"-OK
cat
echo HX-"EOF"-OK
ifconfig te0 192.0.2.1 netmask 255.255.255.0 up
ifconfig te0
ping -n -c 1 192.0.2.2
hxcheck net
ifconfig te0 down
hinv -c network
hxcheck stat
echo HX-"KEY100"-OK

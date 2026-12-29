uname -m
hinv -v
hinv -v -c graphics
hinv -v -c audio
hinv -c misc
hinv -c network
hinv -d te -u 0
stty intr '^C' eof '^D'
sleep 60
echo HX-"INT"-OK
cat
echo HX-"EOF"-OK
hxcheck release
echo release=$?
hxcheck local
ifconfig te0 192.0.2.1 netmask 255.255.255.0 up
ifconfig te0
ping -n -c 1 192.0.2.2
hxcheck net
hxcheck errors
ifconfig te0 down
ifconfig te0 up
hxcheck net
ifconfig te0 down
hinv -s -d te -u 0
echo te0=$?
echo HX-"LOCAL"-OK

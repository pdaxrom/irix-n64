hinv
hinv -c memory
hinv -t cpu
hinv -t fpu
hinv -c serial
hinv -c disk
hinv -c misc
hinv -s -d te -u 0
echo te0=$?
hinv -s -d te -u 1
echo te1=$?
hxcheck bare
ifconfig te0
echo HX-"BARE"-OK

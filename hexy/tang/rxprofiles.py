# Each tuple is payload bytes, number of packets, inter-send delay in us.
# The delay is between send calls on the Mac. The PHY may space frames further.
probe = (1472, 1, 0)
profiles = {
    "short": [(43, 16, 500)] + [(43, 16, 0)] * 5 + [(43, n, 0) for n in (24, 32, 48, 64)] + [probe],
    "mtu": [(1472, 16, us) for us in (5000, 3000, 2000, 1500, 1000, 500, 250, 0)] + [probe],
    "mixed": [(43, 16, 0), (1472, 16, 3000), (43, 16, 500)] * 5 + [probe],
    "steady": [(43, 100, 1000), (1472, 64, 3000)] * 5 + [probe],
    "sweep": [(1472, 48, us) for us in (1000, 750, 500, 400, 300, 250, 200, 0)] * 3 + [probe],
    "soak": [(43, 100, 1000), (1472, 64, 3000), (1472, 48, 1000)] * 20 + [probe],
    # Exercise the 64-slot DDR ring. Each burst has its own recovery probe.
    # The count is one byte on the wire and rxload.c caps a round at 256.
    "pressure": [case for n in (43, 1472) for count in (64, 96, 128, 192)
                 for case in ((n, count, 0), probe)],
}

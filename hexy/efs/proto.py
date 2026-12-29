"""Read the ordered mkfs_efs prototypes emitted by the N64 and IP63 builds."""

def check(ok, message):
    if not ok:
        raise ValueError(str(message))

def tree(proto):
    lines = iter(proto.read_text().splitlines())
    check(next(lines) == "none", proto)
    next(lines)
    check(next(lines).split() == ["d--755", "0", "0"], proto)
    paths = {}
    dirs = [""]
    for line in lines:
        fields = line.split()
        if fields == ["$"]:
            dirs.pop()
            continue
        name, mode, user, group, *data = fields
        path = dirs[-1] + "/" + name
        check(name not in (".", "..") and "/" not in name and path not in paths, path)
        paths[path] = (mode, user, group, *data)
        if mode.startswith("d"):
            dirs.append(path)
    check(not dirs, "unclosed proto")
    return paths

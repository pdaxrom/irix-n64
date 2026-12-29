/* Checks at the common IRIX mountroot boundary on IP63 and IP64. */
static void check_root_device(void)
{
    dev_t dev = hwgraph_path_to_dev("/hw/disk/root");
    if (dev == NODEV || dev != rootdev)
        panic("missing hwgraph root disk");
    hwgraph_vertex_unref(dev_to_vhdl(dev));
}

static void check_root_mount(void)
{
    if (!rootdir || rootdir->v_type != VDIR || rootvfs->vfs_dev != rootdev ||
        !(rootvfs->vfs_flag & VFS_RDONLY) || strcmp(rootfstype, "efs"))
        panic("invalid root mount");
}

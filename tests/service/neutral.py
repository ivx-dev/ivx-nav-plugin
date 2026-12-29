"""neutral.py TAR...: takes the names and numbers of who made it out of a tar's heads, in place: its files stay where they are, for Valhalla's own index
(index.bin) says where in the tar each tile begins. Of town.py and land.py."""
import pathlib, sys, tarfile


def neutral(tar):
    raw = bytearray(pathlib.Path(tar).read_bytes())
    for m in tarfile.open(tar):
        for at in {m.offset, m.offset_data - 512}:                  # a long name's own head too
            raw[at + 108:at + 124] = b"0000000\0" * 2               # user, group
            raw[at + 265:at + 329] = bytes(64)                      # and their names
            raw[at + 148:at + 156] = b" " * 8
            raw[at + 148:at + 156] = b"%06o\0 " % sum(raw[at:at + 512])
    return bytes(raw)


if __name__ == "__main__":
    for one in sys.argv[1:]:
        pathlib.Path(one).write_bytes(neutral(one))

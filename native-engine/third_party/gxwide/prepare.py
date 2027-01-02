"""Apply BitPrism's MD display width fix to a clean b7ad005 checkout."""
import zipfile,sys
from pathlib import Path
def patch(root):
    p=Path(root)/"core/vdp_ctrl.c"
    data=p.read_bytes()
    old=b"bitmap.viewport.w = max_sprite_pixels;"
    # The Wide fork raises the H40 sprite budget to 1024. It must not be used
    # as a framebuffer width during VBlank / early changes to VDP register 12.
    new=b"bitmap.viewport.w = 256 + ((d & 1) << 6) + config.h40_extra_columns * 8;"
    if data.count(old)!=2: raise ValueError("unexpected VDP source")
    # Resolve the extra columns in the same frame as the VDP mode change.
    # BitPrism uses the core's 10-column setting as the Wide switch.
    new=(b"if (config.h40_extra_columns) config.h40_extra_columns = (d & 1) ? 10 : 18;\n          "+new)
    p.write_bytes(data.replace(old,new))
    p=Path(root)/"core/system.c"
    data=p.read_bytes()
    old=b"bitmap.viewport.w += config.h40_extra_columns * 8;"
    if data.count(old)!=2: raise ValueError("unexpected frame setup")
    p.write_bytes(data.replace(old,b"if (config.h40_extra_columns) config.h40_extra_columns = (reg[12] & 1) ? 10 : 18;\n    "+old))
if __name__=="__main__":
    with zipfile.ZipFile(Path(__file__).with_name("gxwide-b7ad005.zip")) as src:
        assert src.comment==b"b7ad005431f5f0b55e559f6d598d1ed2479bf13b"
        root=Path(sys.argv[1])
        if root.exists():raise SystemExit("use a new directory")
        src.extractall(root)
        patch(root/"Genesis-Plus-GX-Wide-main")

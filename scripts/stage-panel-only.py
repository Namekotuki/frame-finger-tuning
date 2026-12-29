import runpy
import sys
from pathlib import Path
from tempfile import TemporaryDirectory


def main():
    payload = Path(sys.argv[1]).resolve(strict=True)
    installer = payload / "stage-frame-release.py"
    text = installer.read_text(encoding="utf-8")
    old = """        if (root / 'frame_finger_correction').exists() and selection.get('current') != release:
            parser.error('Uninstall the registered driver before switching generations')
"""
    new = """        if (root / 'frame_finger_correction').exists() and selection.get('current') != release:
            current = selection.get('current')
            if args.driver or not args.dashboard or not current or not re.fullmatch('[0-9a-f]{64}', current):
                parser.error('Panel-only update requires an installed release and dashboard mode')
            previous = releases / current
            # Older generations predate these companion files (see
            # OWNED_MANIFESTS); missing there means the new release only
            # adds them. Every other companion, and the driver below,
            # must already exist in the previous release unchanged, so a
            # panel-only switch never swaps driver or companion code.
            added_ok = {'reference.py', 'frame-release-dashboard', 'app-icon.png'}
            files_unchanged = not previous.is_symlink() and all(
                ((previous / name).is_file() and not (previous / name).is_symlink()
                 and digest(destination / name) == digest(previous / name))
                or (name in added_ok and not (previous / name).exists()
                    and not (previous / name).is_symlink())
                for name in FILES if name not in ('frame-finger-settings-beta', 'stage-frame-release.py')
            )
            old_installer_path = previous / 'stage-frame-release.py'
            installer_added = not old_installer_path.exists() and not old_installer_path.is_symlink()
            old_installer = old_installer_path.read_text(encoding='utf-8') if old_installer_path.is_file() and not old_installer_path.is_symlink() else ''
            line_break = chr(92) + 'n'
            renamed_installer = old_installer.replace(
                'Name=Frame Finger Correction' + line_break,
                'Name=Frame Finger Tuning' + line_break + 'Name[zh_CN]=Frame 指尖调校' + line_break,
            ).replace(
                "'en_us': {'name': 'Frame 触控调校'}, 'zh_cn': {'name': 'Frame 触控调校'}",
                "'en_us': {'name': 'Frame Finger Tuning'}, 'zh_cn': {'name': 'Frame 指尖调校'}",
            )
            files_unchanged = files_unchanged and (
                installer_added
                or (destination / 'stage-frame-release.py').read_text(encoding='utf-8') in (old_installer, renamed_installer)
            )
            driver = root / 'frame_finger_correction/bin/linuxarm64/driver_frame_finger_correction.so'
            if not files_unchanged or not driver.is_file() or driver.is_symlink() or digest(driver) != digest(destination / 'driver_frame_finger_standalone.so'):
                parser.error('Panel-only update requires identical driver and companion files')
"""
    if text.count(old) != 1:
        raise SystemExit("Unrecognized installer")
    with TemporaryDirectory() as temp:
        migration = Path(temp) / installer.name
        migration.write_text(text.replace(old, new, 1), encoding="utf-8")
        sys.argv = [str(migration), "stage", "--payload", str(payload), "--dashboard"]
        runpy.run_path(str(migration), run_name="__main__")


if __name__ == "__main__":
    main()

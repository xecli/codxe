"""Build the plugin and package its shared storage tree for Xbox 360 and Canary."""
import shutil
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parent
MSBUILD_PATH = Path(r"C:\Windows\Microsoft.NET\Framework\v4.0.30319\MSBuild.exe")
BINARY_PATH = ROOT / "build/Release/bin/codxe.xex"
STAGING_DIR = ROOT / "build/staging"
RESOURCES_PATH = ROOT / "resources"
VERSION_HEADER_PATH = ROOT / "build/Release/obj/git_version.h"
GAME_DIRECTORIES = {
    "415607D1": "iw2",
    "415607E1": "ngl",
    "415607E6": "iw3",
    "415607FF": "qos",
    "4156081C": "t4",
    "41560817": "iw4",
    "41560855": "t5",
    "415608CB": "iw5",
}
REQUIRED_ZONES = {
    "iw3": ("patch_mp",),
    "t4": ("code_post_gfx", "common", "patch", "patch_ui", "patch_mp", "patch_ui_mp"),
}
# Other files a game's data folder must ship, relative to its _codxe folder.
REQUIRED_FILES = {
    "iw5": ("codxe_ui.ff",),
}
# Games whose release ships only some of the mods kept under resources/<game>/_codxe/mods. The others
# are distributed separately (for IW5, cxfonts and gtnw are in the Starter Pack).
RELEASE_MODS = {
    "iw5": ("codjumper",),
}


def read_git_version():
    for line in VERSION_HEADER_PATH.read_text().splitlines():
        if line.startswith("#define GIT_VERSION "):
            return line.split('"')[1]
    raise RuntimeError(f"GIT_VERSION was not found in {VERSION_HEADER_PATH}")


def copy_game_data(game, destination):
    source = RESOURCES_PATH / game / "_codxe"
    skip_config = shutil.ignore_patterns("codxe.json")

    def ignore(directory, names):
        ignored = set(skip_config(directory, names))
        if game in RELEASE_MODS and Path(directory) == source / "mods":
            ignored.update(name for name in names if name not in RELEASE_MODS[game])
        return ignored

    shutil.copytree(source, destination, ignore=ignore)
    (destination / "mods").mkdir(exist_ok=True)
    (destination / "usermaps").mkdir(exist_ok=True)


def package():
    # Shared zones are versioned release resources; rebuilding remains manual.
    for game, names in REQUIRED_ZONES.items():
        for name in names:
            zone = RESOURCES_PATH / game / "_codxe/zone" / (name + ".ff")
            if not zone.is_file() or not zone.stat().st_size:
                raise FileNotFoundError(f"Required {game.upper()} zone missing or empty: {zone}")
    for game, names in REQUIRED_FILES.items():
        for name in names:
            path = RESOURCES_PATH / game / "_codxe" / name
            if not path.is_file() or not path.stat().st_size:
                raise FileNotFoundError(f"Required {game.upper()} file missing or empty: {path}")

    if STAGING_DIR.exists():
        if STAGING_DIR.resolve().parent != (ROOT / "build").resolve():
            raise RuntimeError("Refusing to clear a staging directory outside build/staging")
        shutil.rmtree(STAGING_DIR)
    shared = STAGING_DIR / "_codxe"
    shared.mkdir(parents=True)
    shutil.copy2(BINARY_PATH, shared / "codxe.xex")
    shutil.copytree(RESOURCES_PATH / "xenia", STAGING_DIR / "xenia")

    for title, game in GAME_DIRECTORIES.items():
        copy_game_data(game, shared / "games" / game)
        plugin = STAGING_DIR / "xenia/plugins" / title / "_codxe"
        plugin.mkdir()
        shutil.copy2(BINARY_PATH, plugin / "codxe.xex")
        copy_game_data(game, plugin / "games" / game)
        updates = RESOURCES_PATH / game / "Title Updates"
        if updates.is_dir():
            shutil.copytree(updates, STAGING_DIR / "title-updates" / game)

    # The release ships no maps: every usermaps folder holds only its README.
    for usermaps in STAGING_DIR.rglob("usermaps"):
        extra = [p for p in usermaps.rglob("*") if p.is_file() and p.name != "README.txt"]
        if extra:
            raise RuntimeError(f"A usermaps folder of the release holds files: {extra[:5]}")
    for game, kept in RELEASE_MODS.items():
        for mods in STAGING_DIR.rglob(f"games/{game}/mods"):
            extra = sorted(p.name for p in mods.iterdir() if p.name not in kept)
            if extra:
                raise RuntimeError(f"The {game.upper()} mods folder of the release holds {extra}: {mods}")

    shutil.copy2(ROOT / "LICENSE", STAGING_DIR / "LICENSE")
    licenses = STAGING_DIR / "LICENSES"
    licenses.mkdir()
    shutil.copy2(ROOT / "third_party/xkelib/LICENSE", licenses / "xkelib.txt")
    archive = ROOT / "build" / ("codxe-" + read_git_version())
    shutil.make_archive(str(archive), "zip", root_dir=STAGING_DIR)
    print(f"Test folder: {STAGING_DIR}")
    print(f"ZIP: {archive}.zip")


def main():
    subprocess.run([
        str(MSBUILD_PATH), str(ROOT / "codxe.sln"), "/m", "/p:BuildInParallel=true",
        "/p:Configuration=Release", "/p:Platform=Xbox 360",
    ], cwd=ROOT, check=True)
    package()


if __name__ == "__main__":
    main()

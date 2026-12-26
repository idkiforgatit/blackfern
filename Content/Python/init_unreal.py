"""Runs when the editor starts. Adds Tools > Build Blackfern and builds the map the first time the project is opened.
Blackfern.exe starts the editor with BLACKFERN_LAUNCHER=build: then the map is always built and the editor closes itself."""
import os, time, unreal

LINE = " %s " % unreal.SystemLibrary.get_command_line().lower()
MAP = os.path.join(unreal.SystemLibrary.convert_to_absolute_path(unreal.Paths.project_dir()), "Content", "Blackfern", "Maps", "L_Blackfern.umap") # does_asset_exist() refuses maps
LAUNCHER = os.environ.get("BLACKFERN_LAUNCHER", "")
PLAYING = LAUNCHER == "play" or " -game " in LINE or " -server " in LINE or "-run=" in LINE
_seen = {"ticks": 0, "start": time.time(), "handle": None}

def _close():
    """Saves whatever is left, so that the editor closes without asking."""
    try:
        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        unreal.EditorLoadingAndSavingUtils.save_dirty_packages(world.get_path_name().startswith("/Game/Blackfern/"), True)
    except Exception as x: unreal.log_warning("Blackfern: the last save failed: %s" % x)
    try: unreal.SystemLibrary.quit_editor()
    except Exception: unreal.SystemLibrary.execute_console_command(None, "QUIT_EDITOR")

def _ready():
    """The first ticks come while the editor is still loading. Wait for its window, its level and the asset list."""
    _seen["ticks"] += 1
    if _seen["ticks"] < 40 or time.time() - _seen["start"] < 4: return False
    if unreal.AssetRegistryHelpers.get_asset_registry().is_loading_assets(): return False
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world() is not None

def _first_build(_dt):
    if not _ready(): return
    unreal.unregister_slate_post_tick_callback(_seen["handle"])
    if LAUNCHER != "build" and os.path.isfile(MAP): return
    try:
        import build_blackfern
        build_blackfern.main(quiet=LAUNCHER == "build", done=_close if LAUNCHER == "build" else None)
    except Exception:
        if LAUNCHER == "build": _close()
        raise

def _menu():
    entry = unreal.ToolMenuEntry(name="BuildBlackfern", type=unreal.MultiBlockType.MENU_ENTRY); entry.set_label("Build Blackfern")
    entry.set_string_command(unreal.ToolMenuStringCommandType.PYTHON, "", "import importlib,build_blackfern;importlib.reload(build_blackfern);build_blackfern.main()")
    menus = unreal.ToolMenus.get(); menus.extend_menu("LevelEditor.MainMenu.Tools").add_menu_entry("Scripts", entry); menus.refresh_all_widgets()

if not PLAYING:
    _seen["handle"] = unreal.register_slate_post_tick_callback(_first_build)
    try: _menu()
    except Exception as x: unreal.log_warning("Blackfern menu entry not added: %s" % x)

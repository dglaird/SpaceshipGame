import re
from pathlib import Path
import unreal

# Create a normal, editable level asset with the C++ scene actor and a spawn point.
level_path = "/Game/Maps/SpaceshipStartingLevel"
level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
if not level_editor.new_level(level_path, False):
    raise RuntimeError("Could not create level: " + level_path)

actor_editor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
scene_class = unreal.load_class(None, "/Script/SpaceshipGame.SpaceSceneActor")
if not scene_class:
    raise RuntimeError("SpaceshipGame module did not expose SpaceSceneActor")
scene = actor_editor.spawn_actor_from_class(scene_class, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
scene.set_actor_label("Space Scene (planets, sun, stars)")
start = actor_editor.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(0, 0, 100), unreal.Rotator(0, 0, 0))
start.set_actor_label("Player Start")
if not level_editor.save_current_level():
    raise RuntimeError("Could not save the starting level")

# Make this saved map the editor and packaged-game startup map.
project_dir = Path(unreal.Paths.project_dir())
config_path = project_dir / "Config" / "DefaultEngine.ini"
config = config_path.read_text()
asset_ref = level_path + ".SpaceshipStartingLevel"
for key in ("EditorStartupMap", "GameDefaultMap"):
    config, count = re.subn(r"(?m)^" + key + r"=.*$", key + "=" + asset_ref, config)
    if count == 0:
        config = config.rstrip() + "\n" + key + "=" + asset_ref + "\n"
config_path.write_text(config)
unreal.log("Created and saved " + level_path + " with SpaceSceneActor and PlayerStart; startup maps updated")

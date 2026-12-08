# Architecture

One runtime module, `UAVTrainer`. Gameplay lives in C++; Blueprints are thin children for tuning.

```
Source/UAVTrainer/
  Core/    GameMode (mission director), PlayerController (input), rules, mission generator, AI player
  Player/  The operator character and the handheld controller's cameras
  UAV/     System pawn, flight, the strike, terminal dive
  Recon/   Ground entities (including faces) and the sensor
  World/   Terrain generation and town layout
  FX/      Particle component
  UI/      Slate widgets: HUD, GPS screen, camera feed, pictures
  Tests/   Automation tests
Content/UAV/   Generated materials, sounds, Blueprints and the map
Tools/         Build, smoke test, audio synthesis, asset generation
```

## Flow of control

```
Slate widgets / PlayerController
        | orders
        v
   AUAVGameMode  ----->  AUAVPawn: UFlightComponent, UReconSensorComponent, UAbilityComponent
        ^                                                           |
        | Notify*                                                   v
   AReconEntity  <----------------------- effects ------------ AStrikeDive
```

- The player possesses `AOperatorCharacter`. The system (`AUAVPawn`) is never possessed; the game
  mode spawns it and gives it orders.
- Widgets read state every frame and send orders to the game mode. They hold no game state.
- `AUAVGameMode` owns the mission phase, contacts, selection, the confirm step, the log and the loss count.
- `ASimPlayer` is the AI. Simulation mode drives the game mode directly; the end-to-end test drives Slate input.
  Phase is derived from the flight state, so the two cannot disagree.
- `Core/UAVRules` holds weapons and what they spot, scoring and projection maths as
  pure functions, which is what the unit tests cover.

## The controller's cameras

`UControllerComponent` owns two scene captures.

- **GPS screen:** a narrow-field camera looking straight down, moved by pan and zoom. It renders only
  while the controller is open. `Pick` and `Project` convert between screen and world, so taps and
  overlays line up with the picture.
- **Target photo:** a base-colour capture of the target's head and its features only, so walls and
  lighting do not affect it. Everyone else is seen only through the system's camera.

The system's own camera is a third capture on the pawn. `UReconSensorComponent` aims it at the spot
the player tapped (or the selected contact) and marks which entities are inside the picture. That flag
is what the contact list shows.

## World

`Core/Missions` turns a seed into the town sites and the roster: everyone's face and which guard is the
target. A test checks over many seeds that only the target has the target's face.

`ATerrainActor::Height` is the single source of truth for the mesh, ray picking, flight, entity movement
and line of sight. Collision exists for the player only: on the terrain and the masonry.

Towns are data (`World/Town`): ruined multi-storey buildings made of blocks (walls, floor slabs,
columns, stairs, rubble) and a walking graph with a height per node. People walk the graph, so they
use doorways and stairs. A test asserts that no graph edge crosses a wall, every upper node has a
floor under it and every node is reachable. Geometry is built into transient components when the actor
registers, so the editor viewport shows the world while the map file stays small.

## Extending

| To add | Change |
| --- | --- |
| A hat, facial hair or eyewear | The count in `FFace` and a case in `AReconEntity::BuildHead` |
| More guards, hostages or vehicles | The roster in `Core/Missions.cpp` |
| Enemy detection range, rate of fire | `UAVRules::Weapon`; the cone is `UAVConst::SightHalfAngle` |
| A unit type | `EEntityClass`, the table in `Core/UAVRules.cpp`, a model in `ReconEntity.cpp` |
| Strike range, count or blast | `UAVConst`, `UAbilityComponent` |
| A sound | `Tools/generate_audio.py`, then rerun `Tools/setup_content.py` |

## Blueprints

`BP_UAVGameMode` is the default game mode; its `UAVClass` points at `BP_UAV`, the system. Tune speed,
climb rate, turn rate and endurance on `BP_UAV`'s flight component. `BP_UAVGameMode` exposes the
events `OnContactSeen`, `OnEntityNeutralized` and `OnMissionEnded` for visual scripting. Both are
data-only as shipped.

## Known limits

- Particles are CPU-simulated instanced spheres. Niagara is the upgrade path.
- People, faces, vehicles and the controller are assembled from engine primitives.
- The player has no animated body, cannot be harmed and can walk across the bed of lakes.
- Walls do not block the system camera; upper floors and terrain do.
- Vehicles steer straight and avoid water and towns when patrolling.
- Enemy fire is a hit chance per shot while the unit spots the system; only floors overhead and terrain stop it.
- A unit's cone of sight follows its body, so parked trucks never turn to look.
- People are drawn 1.5 times life size so they show from altitude.
- Keyboard and mouse only. A tap on the map is a left click.
- Single player, Windows only (the only platform built and tested).

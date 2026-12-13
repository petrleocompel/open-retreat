# Sources of the rachel game module (paths relative to src/games/rachel/). Rachel's Retreat fork: on by default;
# -DCHOCO_GAME_RACHEL=OFF leaves it out.
choco_game_module(rachel
  SOURCES
    AudioEvents.cpp
    GameController.cpp
    LevelGoals.cpp
    NirvanaRoom.cpp
    ParticleRuntime.cpp
    RetreatState.cpp
    SpaLevel.cpp
    RachelModule.cpp
    RachelWorld.cpp
    scene/Animators.cpp
    scene/Atlas.cpp
    scene/Scene.cpp
    scene/SceneDoc.cpp
    scene/SceneObjects.cpp
    scene/SceneScript.cpp
    ui/GameWindow.cpp
    ui/LevelScreen.cpp
    ui/MainMenuScreen.cpp
    ui/MutantButton.cpp
    ui/SceneScreen.cpp
  TESTS
    test_rachel.cpp
)

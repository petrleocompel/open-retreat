# Sources of the rachel game module (paths relative to src/games/rachel/). Rachel's Retreat fork: on by default;
# -DCHOCO_GAME_RACHEL=OFF leaves it out.
choco_game_module(rachel
  SOURCES
    RachelModule.cpp
  TESTS
    test_rachel.cpp
)

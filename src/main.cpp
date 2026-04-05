#include "phantasmaria/plugins/enermy.hpp"
#include "phantasmaria/plugins/mana.hpp"
#include "phantasmaria/plugins/particle.hpp"
#include "phantasmaria/plugins/plant.hpp"
#include "phantasmaria/plugins/player.hpp"
#include "phantasmaria/plugins/spawner.hpp"
#include "phantasmaria/plugins/tag.hpp"
#include "phantasmaria/plugins/ui.hpp"
#include "phantasmaria/plugins/window.hpp"
#include "phantasmaria/plugins/physics.hpp"

using namespace phantasmaria::plugin;

int main() {
  phantasmaria::App app;
  app.add_plugins<Window>();
  app.add_plugins<Physics>();
  app.add_plugins<Mana>();
  app.add_plugins<Particle>();
  app.add_plugins<Spawner>();
  app.add_plugins<Player>();
  app.add_plugins<Enermy>();
  app.add_plugins<Plant>();
  app.add_plugins<Tag>();
  app.add_plugins<Ui>();
  app.run();
}

// Made by AI
#include "accursed/alchemy/alchemy.hpp"
#include "accursed/game/engine_modules.hpp"

#include <memory>

#include "accursed/ai/ai.hpp"
#include "accursed/animation/animation.hpp"
#include "accursed/audio/audio.hpp"
#include "accursed/bosses/bosses.hpp"
#include "accursed/blocks/blocks.hpp"
#include "accursed/birthdays/birthdays.hpp"
#include "accursed/builders/builders.hpp"
#include "accursed/building/building.hpp"
#include "accursed/captions/captions.hpp"
#include "accursed/commands/commands.hpp"
#include "accursed/console/console.hpp"
#include "accursed/controls/controls.hpp"
#include "accursed/creatures/creatures.hpp"
#include "accursed/day/day.hpp"
#include "accursed/belts/belts.hpp"
#include "accursed/handling/handling.hpp"
#include "accursed/disasters/disasters.hpp"
#include "accursed/travel/travel.hpp"
#include "accursed/motion/motion.hpp"
#include "accursed/rotation/rotation.hpp"
#include "accursed/effects/effects.hpp"
#include "accursed/errands/errands.hpp"
#include "accursed/effects/sprites.hpp"
#include "accursed/fishing/fishing.hpp"
#include "accursed/fluids/fluids.hpp"
#include "accursed/gameplay/gameplay.hpp"
#include "accursed/input/input.hpp"
#include "accursed/interface/interface.hpp"
#include "accursed/labor/labor.hpp"
#include "accursed/machines/machines.hpp"
#include "accursed/magic/magic.hpp"
#include "accursed/mainmenu/main_menu.hpp"
#include "accursed/map/map.hpp"
#include "accursed/modding/modding.hpp"
#include "accursed/modding/scripts.hpp"
#include "accursed/music/music.hpp"
#include "accursed/names/names.hpp"
#include "accursed/network/network.hpp"
#include "accursed/physics/physics.hpp"
#include "accursed/processing/processing.hpp"
#include "accursed/rendering/rendering.hpp"
#include "accursed/rigging/rigging.hpp"
#include "accursed/saves/saves.hpp"
#include "accursed/log/log.hpp"
#include "accursed/gestures/gestures.hpp"
#include "accursed/holding/holding.hpp"
#include "accursed/people/people.hpp"
#include "accursed/towns/towns.hpp"
#include "accursed/looks/looks.hpp"
#include "accursed/skills/skills.hpp"
#include "accursed/food/food.hpp"
#include "accursed/growing/growing.hpp"
#include "accursed/stations/stations.hpp"
#include "accursed/tools/tools.hpp"
#include "accursed/attributes/attributes.hpp"
#include "accursed/equipment/equipment.hpp"
#include "accursed/factions/factions.hpp"
#include "accursed/raids/raids.hpp"
#include "accursed/bands/bands.hpp"
#include "accursed/senses/senses.hpp"
#include "accursed/prices/prices.hpp"
#include "accursed/races/races.hpp"
#include "accursed/dangers/dangers.hpp"
#include "accursed/companions/companions.hpp"
#include "accursed/guide/guide.hpp"
#include "accursed/assembly/assembly.hpp"
#include "accursed/shooting/shooting.hpp"
#include "accursed/workmanship/workmanship.hpp"
#include "accursed/lairs/lairs.hpp"
#include "accursed/families/families.hpp"
#include "accursed/outfits/outfits.hpp"
#include "accursed/graves/graves.hpp"
#include "accursed/sky/sky.hpp"
#include "accursed/weather/weather.hpp"
#include "accursed/work/work.hpp"
#include "accursed/vehicles/vehicles.hpp"
#include "accursed/world/world_module.hpp"

namespace accursed {

namespace {

class NoGraphics final : public GraphicsBackend {
public:
    void start(void*) override {}
    Image draw(const Frame&, bool) override { return {}; }
};

// No window and no keys, so that checking a game disturbs nothing.
class NoWindow final : public Module, public Platform {
public:
    ModuleInfo info() const override { return {"AI_accursed-no-window", {0, 1}, {{"platform", {1, 6}}}, {}}; }
    void start(Kernel& kernel) override { kernel.provide<Platform>(*this); }

    WindowSize windowSize() const override { return {320, 240}; }
    bool closeRequested() const override { return false; }
    bool focused() const override { return true; }
    std::vector<std::string> attachedKeyboards() const override { return {}; }
    std::vector<Device> devices() const override { return {}; }
    void setTitle(const std::string&) override {}
    double secondsSinceStart() const override { return 0; }
    void* nativeWindow() const override { return nullptr; }
};

} // namespace

void addEngineModules(Kernel& kernel, const EngineOptions& options) {
    if (options.draws) kernel.add(makePlatform(options.window));
    else kernel.add(std::make_unique<NoWindow>());
    kernel.add(std::make_unique<WorldModule>(EnvironmentChoice{.environment = "3D"}));
    kernel.add(makePhysics());
    kernel.add(options.draws ? makeRendering() : makeRendering([] { return std::make_unique<NoGraphics>(); }));
    kernel.add(makeRigging());
    kernel.add(makeAnimation());
    kernel.add(makeBlocks());
    kernel.add(makeAudio(options.sound));
    kernel.add(makeInput());
    kernel.add(makeControlsMenu());
    kernel.add(makeCaptions(options.captions));
    kernel.add(makeWork());
    kernel.add(makeAssets());
    kernel.add(makeAi());
    kernel.add(makeCommands());
    kernel.add(makeGameParts());
    kernel.add(makeSaves());
    kernel.add(makeEffects());
    kernel.add(makeSprites());
    kernel.add(makeMusic());
    kernel.add(makeInterface());
    kernel.add(makeMainMenu());
    if (options.usesMods) kernel.add(makeMods());
    kernel.add(makeScripts());
    kernel.add(makeWorldBuilding());
    kernel.add(makeFluids());
    kernel.add(makeDay());
    kernel.add(makeCreatures());
    kernel.add(makeGameplay());
    kernel.add(makeSkills());
    kernel.add(makeFood());
    kernel.add(makeTools());
    kernel.add(makeGrowing());
    kernel.add(makeFishing());
    kernel.add(makeEquipment());
    kernel.add(makeAttributes());
    kernel.add(makeMagic());
    kernel.add(makeHolding());
    kernel.add(makeGestures());
    kernel.add(makeStations());
    kernel.add(makeProcessing());
    kernel.add(makeAssembly());
    kernel.add(makeWorkmanship());
    kernel.add(makeAlchemy());
    kernel.add(makePrices());
    kernel.add(makeShooting());
    kernel.add(makeLooks());
    kernel.add(makeNetwork());
    kernel.add(makeSky());
    kernel.add(makeMachines());
    kernel.add(makeNames());
    kernel.add(makePeople());
    kernel.add(makeTowns());
    kernel.add(makeFamilies());
    kernel.add(makeGraves());
    kernel.add(makeSenses());
    kernel.add(makeRaces());
    kernel.add(makeDangers());
    kernel.add(makeFactions());
    kernel.add(makeRaids());
    kernel.add(makeBands());
    kernel.add(makeCompanions());
    kernel.add(makeGuide());
    kernel.add(makeLairs());
    kernel.add(makeOutfits());
    kernel.add(makeBosses());
    kernel.add(makeErrands());
    kernel.add(makeBuilders());
    kernel.add(makeLabor());
    kernel.add(makeBirthdays());
    kernel.add(makeWeather());
    kernel.add(makeDisasters());
    kernel.add(makeTravel());
    kernel.add(makeRotation());
    kernel.add(makeMotion());
    kernel.add(makeVehicles());
    kernel.add(makeBelts());
    kernel.add(makeHandling());
    kernel.add(makeWorldMap());
    kernel.add(makeLog());
    if (!options.still) kernel.add(makeConsole());
    if (options.mods) options.mods(kernel);
    // The game comes last, so that everything it can use has started before its files are read.
    kernel.add(makeProject(options.game, options.extras, options.still));
}

void chooseModules(Kernel& kernel, const GameInfo& game) {
    for (const auto& [contract, module] : game.modules) kernel.choose(contract, module);
}

void checkGame(const std::filesystem::path& folder) {
    const GameInfo game = readGameInfo(folder);
    Kernel kernel;
    addEngineModules(kernel, {.game = folder, .sound = "silent", .draws = false});
    chooseModules(kernel, game);
    kernel.start();
}

} // namespace accursed

#include "game/game.hpp"
#include <iostream>
#include <stdexcept>
#include "render/visibility.hpp"
#include "render/hud.hpp"
using namespace veyra;
static void expect(bool yes,const char* label){if(!yes)throw std::runtime_error(label);}
int main(int argc,char** argv){
    try{
        if(argc<2)throw std::runtime_error("asset folder argument required");
        Game game(argv[1]);
        expect(game.importedModels==2,"expected both included CC0 model imports");
        expect(game.assets.meshes().size()>2,"expected imported meshes");
        expect(game.assets.images().size()>=15,"expected decoded external and procedural textures");
        unsigned mapped=0;
        for(const auto& m:game.assets.materials())if(m.normalStrength>0&&m.metalRough!=2){
            expect(!game.assets.image(m.normal).srgb&&!game.assets.image(m.metalRough).srgb,"data maps must be linear");
            ++mapped;
        }
        expect(mapped>=3,"expected normal and packed roughness/metallic maps");
        expect(game.world.family.size()==2,"expected household");
        expect(!game.world.free({0,2.5f}),"partition must collide");
        expect(game.world.free({0,0}),"door gap must be walkable");
        for(auto& actor:game.world.family)for(auto& station:game.world.stations){
            if(game.world.route(actor.position,station.approach).empty())
                throw std::runtime_error("unreachable station "+station.name+" for "+actor.name);
        }
        expect(game.world.sim().state().agents.size()==36,"shared town has 36 residents");
        auto before=game.world.family[0].position;
        auto food=game.world.sim().needs(1)[0];
        auto start=game.world.sim().state().now;
        for(int i=0;i<22*60;++i)game.tick(1.f/60.f);
        expect(game.world.sim().state().now>=start+32,"render-independent clock not advanced");
        expect(glm::length(game.world.family[0].position-before)>.3f,"NPC proxy should walk for its core intention");
        expect(game.world.sim().needs(1)[0]>food,"authoritative NPC should restore hunger");
        expect(game.world.sim().state().metrics.meals>0,"town did not run outside local scene");
        for(auto& actor:game.world.family)if(actor.visible)expect(game.world.free(actor.position),"NPC collision invariant");
        game.world.sim().validate();
        Game manual(argv[1]);
        manual.world.player.position={5,-2};
        auto playerFood=manual.world.sim().needs(0)[0];
        manual.world.interact();
        expect(manual.world.player.station>=0,"player action was not scheduled");
        for(int i=0;i<19*60;++i)manual.tick(1.f/60.f);
        expect(manual.world.sim().needs(0)[0]>playerFood,"player interaction should restore authoritative need");
        manual.world.player.position={-2.5f,1.5f};
        manual.input(Input{.toggleCamera=true});
        expect(manual.snapshot().draws.size()>manual.geometry.size(),"third-person player render proxy");
        // Physical traversal drives the authoritative controlled resident's site.
        Game district(argv[1],3,42);
        auto walkTo=[&](Vec2 target){
            auto route=district.world.route(district.world.player.position,target);
            expect(!route.empty(),"district station path");
            for(auto point:route){
                for(int i=0;i<1500;++i){
                    auto delta=point-district.world.player.position;float len=glm::length(delta);
                    if(len<.015f)break;
                    district.world.movePlayer(delta/len*std::min(len,.035f));district.world.tick(1.f/60.f);
                }
            }
            expect(glm::length(district.world.player.position-target)<.08f,"physical player reaches station");
            expect(district.world.sim().agent(0).site==district.world.siteAt(target),"controlled site follows physical movement");
        };
        auto completed=[&](life::EventType type){for(auto& e:district.world.sim().state().recentEvents)if(e.actor==0&&e.type==type)return true;return false;};
        walkTo({5,-2});
        for(int attempt=0;attempt<5&&district.world.nearbyStation()<0;++attempt)district.world.waitMinutes(15);
        district.world.interact();
        expect(district.world.player.station>=0,"fridge becomes available for player");
        district.world.waitMinutes(25);
        expect(completed(life::EventType::Ate),"player actually consumed food");
        walkTo({14,-7});district.world.interact();
        expect(district.world.sim().agent(0).intention.current()&&district.world.sim().agent(0).intention.current()->action==life::Action::BuyGroceries,"player purchase scheduled at market");
        auto file=std::filesystem::temp_directory_path()/"veyra-test-game.vyg";
        expect(district.physicalProps().size()>=7,"physical household props");
        auto physical=district.physicalProps().front().id;
        auto propState=district.world.physicsWorld().body(physical);
        district.saveGame(file);Game restored(argv[1],3,99);restored.loadGame(file);std::filesystem::remove(file);
        expect(district.world.sim().digest()==restored.world.sim().digest(),"unified checkpoint preserves active transaction and world");
        expect(glm::length(district.world.player.position-restored.world.player.position)<.001f,"checkpoint preserves actual position");
        auto restoredProp=restored.world.physicsWorld().body(physical);
        expect(glm::length(propState.position-restoredProp.position)<.0001f&&glm::length(propState.linear-restoredProp.linear)<.0001f,"checkpoint preserves rigid body state");
        district.world.waitMinutes(15);restored.world.waitMinutes(15);
        expect(completed(life::EventType::Purchased),"player purchased from shared market");
        expect(district.world.sim().digest()==restored.world.sim().digest(),"checkpoint continuation identical");
        walkTo({-15,-7});district.world.interact();district.world.waitMinutes(20);
        expect(district.world.sim().agent(0).employer!=life::none,"player hired by shared firm");
        auto employer=district.world.sim().agent(0).employer;
        walkTo(district.world.zones[3+employer].spawn);
        district.world.interact();expect(district.world.sim().agent(0).intention.current()&&district.world.sim().agent(0).intention.current()->action==life::Action::Work,"player shift active");
        auto due=district.world.sim().agent(0).intention.due;
        district.world.waitMinutes(due-district.world.sim().state().now);
        expect(district.world.sim().agent(0).earned>0&&completed(life::EventType::Worked),"player wages through firm budget");
        district.world.sim().validate();
        expect(district.world.physicsWorld().stats().characters>=1,"player physical capsule active");
        auto scene=district.snapshot();expect(scene.hud.needs==district.world.sim().needs(0),"HUD reads authority");
        expect(!buildHud(scene.hud,1280,720).empty(),"HUD generated");
        Visibility visibility(district.assets);
        Mat4 vp=glm::perspectiveRH_ZO(glm::radians(75.f),16.f/9.f,.05f,120.f)*glm::lookAtRH(Vec3(0,2,0),Vec3(0,2,-1),Vec3(0,1,0));
        auto baseline=visibility.build(scene,vp,false),optimized=visibility.build(scene,vp,true);
        expect(optimized.submitted+optimized.culled==baseline.submitted,"frustum accounting");
        expect(optimized.culled>0&&optimized.batches.size()<baseline.batches.size(),"optimization culls and batches");
        uint64_t total=0;for(auto& b:optimized.batches)total+=b.count;
        expect(total==optimized.submitted,"instance ranges cover visible objects");
        DrawItem behind{district.assets.cube(),0,transform({0,2,10})};
        DrawItem ahead{district.assets.cube(),0,transform({0,2,-10})};
        expect(!visibility.visible(behind,vp)&&visibility.visible(ahead,vp),"Vulkan clip-space frustum");
        std::cout<<"PASS: model import, decoded images, collision, routes, projected NPC intention, shared city clock, authoritative player action and camera, district walk, shopping, hiring, shift, checkpoint, HUD, frustum and instancing\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}

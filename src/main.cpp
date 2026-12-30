#include "game/game.hpp"
#include "platform/window.hpp"
#include "render/vulkan/renderer.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <thread>
#include <string_view>
int main(int argc,char** argv){
    using namespace veyra;
    try{
        RenderQuality quality;
        bool x11=false,validation=false,third=false,headless=false,optimized=true,showHud=true;
        uint64_t maxFrames=0,seed=42;
        size_t residents=36;
        std::filesystem::path root=std::filesystem::canonical("/proc/self/exe").parent_path();
        std::filesystem::path assets=root/"assets",shaders=root/"shaders",capture;
        std::string preview;
        std::filesystem::path saveLife,loadLife,saveGame,loadGame;
        for(int i=1;i<argc;++i){
            std::string_view arg=argv[i];
            auto next=[&](){if(++i>=argc)throw std::runtime_error("missing argument");return argv[i];};
            if(arg=="--x11")x11=true;
            else if(arg=="--headless")headless=true;
            else if(arg=="--validation")validation=true;
            else if(arg=="--baseline-render")optimized=false;
            else if(arg=="--render-scale")quality.scale=std::stof(next());
            else if(arg=="--exposure")quality.exposure=std::stof(next());
            else if(arg=="--no-bloom")quality.bloom=false;
            else if(arg=="--no-fxaa")quality.fxaa=false;
            else if(arg=="--no-hud")showHud=false;
            else if(arg=="--third-person")third=true;
            else if(arg=="--frames")maxFrames=std::stoull(next());
            else if(arg=="--population")residents=std::stoull(next());
            else if(arg=="--seed")seed=std::stoull(next());
            else if(arg=="--save-life")saveLife=next();
            else if(arg=="--save-game")saveGame=next();
            else if(arg=="--load-game")loadGame=next();
            else if(arg=="--load-life")loadLife=next();
            else if(arg=="--assets")assets=next();
            else if(arg=="--shaders")shaders=next();
            else if(arg=="--capture")capture=next();
            else if(arg=="--preview")preview=next();
            else throw std::runtime_error("unknown argument: "+std::string(arg));
        }
        if(headless&&!maxFrames)throw std::runtime_error("--headless requires --frames N");
        if(!preview.empty()&&(!headless||(preview!="living"&&preview!="office"&&preview!="district"&&preview!="physics")))
            throw std::runtime_error("--preview living|office|district|physics is a headless diagnostic");
        Game game(assets,residents,seed);
        if(!loadGame.empty()&&!loadLife.empty())throw std::runtime_error("choose one checkpoint format");
        if(!loadGame.empty())game.loadGame(loadGame);
        if(!loadLife.empty())game.world.useSimulation(life::Simulation::load(loadLife));
        std::cout<<"Assets: "<<game.assets.meshes().size()<<" meshes, "<<game.assets.images().size()<<" images; Imported props: "<<game.importedModels<<"\n";
        if(third)game.input(Input{.toggleCamera=true});
        Window window(x11,headless);
        VulkanRenderer renderer(window,game.assets,shaders,validation,optimized,quality);
        using Clock=std::chrono::steady_clock;
        auto last=Clock::now();
        double acc=0,titleTimer=1;
        constexpr double dt=1.0/60.0;
        bool requested=false;
        while(!maxFrames||renderer.framesRendered()<maxFrames){
            auto input=window.poll();if(input.quit)break;
            auto now=Clock::now();double elapsed=std::clamp(std::chrono::duration<double>(now-last).count(),0.0,.1);last=now;if(headless)elapsed=dt;acc+=elapsed;
            game.input({{input.walkX,input.walkY},{input.mouseX,input.mouseY},input.sprint,input.toggleCamera,input.interact,input.talk,input.wait,input.jump,input.crouch,input.grab,input.door});
            while(acc>=dt){game.tick(float(dt));acc-=dt;}
            if(!capture.empty()&&!requested&&(!maxFrames||renderer.framesRendered()+1>=maxFrames)){
                renderer.captureNext(capture);requested=true;
            }
            auto before=renderer.framesRendered();
            auto scene=game.snapshot();scene.hud.enabled=showHud;
            if(!preview.empty()){
                scene.camera.eye=preview=="physics"?Vec3(-7.4f,2.15f,9.1f):preview=="district"?Vec3(9,7,18):preview=="office"?Vec3(1.2f,1.65f,2.9f):Vec3(-1.25f,1.7f,-.65f);
                Vec3 target=preview=="physics"?Vec3(-4.1f,.9f,4.8f):preview=="district"?Vec3(0,1,0):preview=="office"?Vec3(4,.7f,.4f):Vec3(-4,.75f,1.4f);
                scene.camera.forward=glm::normalize(target-scene.camera.eye);
                scene.camera.fov=78;scene.daylight=1;
            }
            renderer.draw(scene);
            if(before==renderer.framesRendered())std::this_thread::sleep_for(std::chrono::milliseconds(16));
            titleTimer+=elapsed;
            if(titleTimer>.25){window.title(game.status());titleTimer=0;}
        }
        renderer.waitIdle();
        game.world.sim().validate();
        if(!saveLife.empty())game.world.sim().save(saveLife);
        if(!saveGame.empty())game.saveGame(saveGame);
        auto rs=renderer.stats();
        if(rs.frames)std::cout<<"Render profile ("<<(optimized?"optimized":"baseline")<<") frames="<<rs.frames
            <<" candidates="<<rs.candidates<<" visible="<<rs.visible<<" culled="<<rs.culled
            <<" main_draws="<<rs.drawCalls<<" shadow_draws="<<rs.shadowCalls
            <<" scene="<<rs.sceneWidth<<"x"<<rs.sceneHeight<<" output="<<rs.outputWidth<<"x"<<rs.outputHeight
            <<" bloom="<<quality.bloom<<" fxaa="<<quality.fxaa<<" exposure="<<quality.exposure
            <<" triangles="<<rs.triangles<<" cpu_prepare_ms="<<rs.preparationMs
            <<" gpu_samples="<<rs.gpuSamples<<" gpu_ms="<<rs.gpuMs<<"\n";
        std::cout<<"Rendered "<<renderer.framesRendered()<<" frames; validation errors: "<<renderer.validationErrors()<<"\n";
        return renderer.validationErrors()?2:0;
    }catch(const std::exception& e){std::cerr<<"Veyra: "<<e.what()<<"\n";return 1;}
}

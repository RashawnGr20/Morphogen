#include "viewer/Engine.h"
#include <iostream>

void Engine::initialize() 
{
    frameCount = 0; 
    renderer.initialize(); 

}


void Engine::shutdown()
{
    std::cout << "engine shutdown\n"; 
    renderer.shutdown(); 

}

void Engine::update() 
{ 
    if (frameCount % 60 == 0 ) { 
    std::cout << "current frame: " << frameCount << "\n"; 
 }
   
}

void Engine::run()
{
    initialize(); 
    isRunning = true; 
    std::cout << "engine is running\n";
    
    while(isRunning && !renderer.shouldClose()) { 
        update();   
        renderer.render(frameCount);

        frameCount += 1;
    }
    shutdown(); 
}

Engine::Engine() 
{
    std::cout << "engine created\n";
    isRunning = false;  
    frameCount = 0; 
}



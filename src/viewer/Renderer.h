#pragma once 
#include "viewer/Window.h"
#include "core/Vec3.h"

class Renderer 
{ 
    public :
        Renderer(); 
        void initialize();
        void render(int frameCount);
        void shutdown();
        bool shouldClose(); 

    private : 
        Window window;
        morphogen::Vec3 clearColor;

};
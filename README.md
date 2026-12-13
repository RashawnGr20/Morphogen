# Morphogen

Morphogen is a GPU-accelerated parametric design engine written in C++ and CUDA. A design is described as a set of constraints, and the engine evaluates candidate designs against them, sweeps their parameters, and renders the results. The engine is domain-agnostic. The first domain is architecture, where it currently generates floor plans from constraints such as area, circulation, glazing, and direct sun.

The full plan is to let a user type a design brief in plain language, have a Claude-powered agent turn it into machine-checkable constraints, and iterate with the engine until the constraints pass. A second domain, PC airflow (a 2D heatsink channel, a 3D cooler, and a case), will follow, along with a frozen JSON API and a measured evaluation of whether the tools help.

## Stack

C++, CUDA, OpenGL, GLFW, Dear ImGui, CMake. 

## Status
Working on Domain interface extraction. 

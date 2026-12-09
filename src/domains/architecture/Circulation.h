#pragma once
#include "domains/architecture/Design.h"
#include "domains/architecture/Realize.h"

#include <vector>

namespace morphogen::architecture {

struct Point2
{
    double x = 0.0;
    double y = 0.0;
};

struct GraphEdge
{
    int to = -1;
    double length = 0.0;
};

struct CirculationGraph
{
    std::vector<Point2> points;
    std::vector<std::vector<GraphEdge>> edges;
    int roomCount = 0;
    int entryNode = -1;
};

CirculationGraph buildCirculationGraph(const Design& design, const RealizedPlan& plan);

std::vector<double> shortestDistances(const CirculationGraph& graph, int source);

}

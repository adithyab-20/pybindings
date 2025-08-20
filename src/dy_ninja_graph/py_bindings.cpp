#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/vector.h>

#include "dy_ninja_graph/DyGraph.h"

namespace nb = nanobind;
using namespace nb::literals;

NB_MODULE(_dy_ninja_graph, m) {
  m.doc() = "Dynamic Ninja Graph Library";

  nb::class_<dy_ninja_graph::DyGraph>(m, "DyGraph",
                                      "Dynamic ninja dependency graph")
      .def(nb::init<>(), "Create new graph")

      .def("add_rule", &dy_ninja_graph::DyGraph::add_rule, "name"_a,
           "command"_a, "Add build rule")
      .def("add_edge", &dy_ninja_graph::DyGraph::add_edge, "inputs"_a,
           "outputs"_a, "rule_name"_a, "Add dependency edge")

      .def("get_dependencies", &dy_ninja_graph::DyGraph::get_dependencies,
           "target"_a, "Get target dependencies")

      .def("clear", &dy_ninja_graph::DyGraph::clear, "Reset build flags")
      .def("reset", &dy_ninja_graph::DyGraph::reset, "Complete reset")

      .def("build", &dy_ninja_graph::DyGraph::build, "target"_a, "Build target")
      .def("generate_graphviz", &dy_ninja_graph::DyGraph::generate_graphviz,
           "targets"_a = std::vector<std::string>{},
           "Generate GraphViz dot format")
      .def("export_graph_png", &dy_ninja_graph::DyGraph::export_graph_png,
           "filename"_a, "targets"_a = std::vector<std::string>{},
           "Export graph as PNG");

  m.attr("__version__") = "1.0.0";
}
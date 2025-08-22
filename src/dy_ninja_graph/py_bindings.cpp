#include <nanobind/nanobind.h>
#include <nanobind/stl/filesystem.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/vector.h>

#include "dy_ninja_graph/DyGraph.h"

namespace nb = nanobind;
using namespace nb::literals;

NB_MODULE(_core, m) {
  m.doc() = "High-performance C++ core for the DyGraph library";

  nb::class_<dy_ninja_graph::DyGraph>(m, "DyGraph",
                                      "Dynamic ninja dependency graph manager")
      .def(nb::init<>(), "Create a new, empty graph.")
      .def_static(
          "from_project", &dy_ninja_graph::DyGraph::fromProject, "build_dir"_a,
          "Load a graph from a project directory, using the binary cache if available.")
      .def_static("from_state_file", &dy_ninja_graph::DyGraph::fromState,
                  "path"_a,
                  "Load a graph directly from a binary state cache file.")
      .def_static("from_ninja_file", &dy_ninja_graph::DyGraph::fromNinjaFile,
                  "build_dir"_a,
                  "Load a graph by parsing a build.ninja file.")
      .def("save_state", &dy_ninja_graph::DyGraph::saveState, "path"_a,
           "Save the current graph state to a binary cache file.")
      .def("add_rule", &dy_ninja_graph::DyGraph::add_rule, "name"_a,
           "command"_a, "Add a new build rule.")
      .def("add_edge", &dy_ninja_graph::DyGraph::add_edge, "inputs"_a,
           "outputs"_a, "rule_name"_a,
           "Add a new dependency edge to the graph.")
      .def("get_dependencies", &dy_ninja_graph::DyGraph::get_dependencies,
           "target"_a, "Get the direct dependencies of a target.")
      .def("build", &dy_ninja_graph::DyGraph::build, "target"_a,
           "Build a specific target using the in-memory graph.")
      .def("generate_graphviz", &dy_ninja_graph::DyGraph::generate_graphviz,
           "targets"_a = std::vector<std::string>{},
           "Generate a GraphViz dot format representation of the graph.")
      .def("export_graph_png", &dy_ninja_graph::DyGraph::export_graph_png,
           "filename"_a, "targets"_a = std::vector<std::string>{},
           "Export the current graph or a subgraph to a PNG image.")
      .def("clear", &dy_ninja_graph::DyGraph::clear,
           "Reset build flags for all nodes in the graph.")
      .def("reset", &dy_ninja_graph::DyGraph::reset,
           "Completely reset the graph to an empty state.");

  m.attr("__version__") = "0.2.0";
}
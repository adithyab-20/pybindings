// src/dy_ninja_graph/DyGraph.cpp
#include "dy_ninja_graph/DyGraph.h"

#include <cstdlib>
#include <ctime>
#include <fstream>
#include <functional>
#include <iostream>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "build.h"
#include "build_log.h"
#include "deps_log.h"
#include "disk_interface.h"
#include "eval_env.h"
#include "exit_status.h"
#include "graph.h"
#include "state.h"
#include "status.h"

namespace dy_ninja_graph {

class DyGraph::Impl {
 public:
  Impl() = default;
  ~Impl() = default;

  State state_;
  BindingEnv bindings_;
};

DyGraph::DyGraph() : pimpl_(std::make_unique<Impl>()) {}

DyGraph::~DyGraph() = default;

DyGraph::DyGraph(DyGraph&& other) noexcept = default;

DyGraph& DyGraph::operator=(DyGraph&& other) noexcept = default;

void DyGraph::add_rule(const std::string& rule_name,
                       const std::string& rule_command) {
  if (pimpl_->bindings_.LookupRule(rule_name) != nullptr) {
    throw std::runtime_error("Rule '" + rule_name + "' already exists");
  }

  auto rule = std::make_unique<Rule>(rule_name);

  EvalString command;
  command.AddText(rule_command);
  rule->AddBinding("command", command);

  pimpl_->bindings_.AddRule(std::move(rule));
}

void DyGraph::add_edge(const std::vector<std::string>& edge_inputs,
                       const std::vector<std::string>& edge_outputs,
                       const std::string& rule_name) {
  const Rule* rule = pimpl_->bindings_.LookupRule(rule_name);
  if (rule == nullptr) {
    throw std::runtime_error("Rule '" + rule_name + "' not found");
  }

  Edge* edge = pimpl_->state_.AddEdge(rule);
  if (edge == nullptr) {
    throw std::runtime_error("Failed to create edge");
  }

  for (const auto& input : edge_inputs) {
    pimpl_->state_.AddIn(edge, input, 0);
  }

  for (const auto& output : edge_outputs) {
    pimpl_->state_.AddOut(edge, output, 0, nullptr);
  }
}

std::vector<std::string> DyGraph::get_dependencies(
    const std::string& target) const {
  std::vector<std::string> deps;
  Node* target_node = pimpl_->state_.LookupNode(target);
  if (target_node == nullptr) {
    throw std::runtime_error("Target '" + target + "' not found");
  }

  std::function<void(Node*)> collect_deps = [&](Node* node) {
    if (node != nullptr && node->in_edge() != nullptr) {
      for (Node* input : node->in_edge()->inputs_) {
        deps.push_back(input->path());
        collect_deps(input);
      }
    }
  };

  collect_deps(target_node);
  return deps;
}

void DyGraph::build(const std::string& target) {
  Node* target_node = pimpl_->state_.LookupNode(target);
  if (target_node == nullptr) {
    throw std::runtime_error("Target '" + target + "' not found");
  }

  BuildConfig config;
  config.verbosity = BuildConfig::NORMAL;
  config.dry_run = false;
  config.parallelism = 1;

  std::unique_ptr<Status> status(Status::factory(config));
  if (status == nullptr) {
    throw std::runtime_error("Failed to create status");
  }

  RealDiskInterface disk_interface;
  
  // Create minimal log instances that won't write to persistent files
  // These are needed because ninja's DependencyScan requires non-null pointers
  BuildLog build_log;
  DepsLog deps_log;
  
  Builder builder(&pimpl_->state_, config, &build_log, &deps_log, &disk_interface,
                  status.get(), 0);

  std::string err;
  if (!builder.AddTarget(target_node, &err)) {
    throw std::runtime_error("Failed to add target: " + err);
  }

  if (builder.AlreadyUpToDate()) {
    std::cout << "ninja: Target '" << target << "' is up to date.\n";
    return;
  }

  std::cout << "ninja: Building target '" << target << "'...\n";
  const ExitStatus result = builder.Build(&err);

  if (result != ExitSuccess) {
    throw std::runtime_error("Build failed: " + err);
  }

  std::cout << "ninja: Build completed successfully!\n";
}

std::string DyGraph::generate_graphviz(
    const std::vector<std::string>& targets) const {
  std::ostringstream output;

  output << "digraph ninja {\n";
  output << "  rankdir=\"LR\"\n";
  output << "  node [fontsize=10, shape=box, height=0.25]\n";
  output << "  edge [fontsize=10]\n\n";

  std::set<const Edge*> visited_edges;

  if (targets.empty()) {
    for (const auto* edge : pimpl_->state_.edges_) {
      if (!visited_edges.contains(edge)) {
        for (Node* node_output : edge->outputs_) {
          output << "  \"" << node_output->path() << "\"\n";
        }
        visited_edges.insert(edge);
      }
    }
  } else {
    for (const std::string& target : targets) {
      Node* node = pimpl_->state_.LookupNode(target);
      if (node != nullptr) {
        output << "  \"" << node->path() << "\"\n";
      }
    }
  }

  output << "}\n";
  return output.str();
}

void DyGraph::visualize_graph(const std::string& filename,
                              const std::vector<std::string>& targets) const {
  const std::string dot_content = generate_graphviz(targets);

  const std::string temp_dot =
      "/tmp/dygraph_" + std::to_string(std::time(nullptr)) + ".dot";

  std::ofstream dot_file(temp_dot);
  if (!dot_file) {
    throw std::runtime_error("Failed to create temporary dot file");
  }
  dot_file << dot_content;
  dot_file.close();

  const std::string cmd = "dot -Tpng " + temp_dot + " -o" + filename;
  const int result = std::system(cmd.c_str());

  // Cast to void to silence cert-err33-c warning
  static_cast<void>(std::remove(temp_dot.c_str()));

  if (result != 0) {
    throw std::runtime_error("Failed to generate visualization");
  }

  std::cout << "Graph visualization saved to: " << filename << '\n';
}

void DyGraph::export_graph_png(const std::string& filename,
                               const std::vector<std::string>& targets) const {
  visualize_graph(filename, targets);
}

void DyGraph::clear() {
  // Reset build flags for all nodes
  for (const auto* edge : pimpl_->state_.edges_) {
    for (Node* node : edge->outputs_) {
      node->set_dirty(false);
    }
  }
}

void DyGraph::reset() {
  // Complete reset of the graph
  pimpl_->state_.Reset();
}

} // namespace dy_ninja_graph
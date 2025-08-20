#include "dy_ninja_graph/DyGraph.h"

#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>

#include "build.h"
#include "build_log.h"
#include "deps_log.h"
#include "disk_interface.h"
#include "eval_env.h"
#include "graphviz.h"
#include "state.h"
#include "status.h"

namespace dy_ninja_graph {

class DyGraph::Impl {
 public:
  State state_;
  BindingEnv bindings_;

  Impl() = default;
  ~Impl() = default;
};

DyGraph::DyGraph() : pimpl_(std::make_unique<Impl>()) {}

DyGraph::~DyGraph() = default;

void DyGraph::add_rule(const std::string& name, const std::string& command) {
  if (pimpl_->bindings_.LookupRule(name)) {
    throw std::runtime_error("Rule '" + name + "' already exists");
  }

  auto rule = std::make_unique<Rule>(name);

  EvalString cmd;
  cmd.AddText(command);
  rule->AddBinding("command", cmd);

  pimpl_->bindings_.AddRule(std::move(rule));
}

void DyGraph::add_edge(const std::vector<std::string>& inputs,
                       const std::vector<std::string>& outputs,
                       const std::string& rule_name) {
  const Rule* rule = pimpl_->bindings_.LookupRule(rule_name);
  if (!rule) {
    throw std::runtime_error("Rule not found: " + rule_name);
  }

  Edge* edge = pimpl_->state_.AddEdge(rule);

  for (const auto& input : inputs) {
    pimpl_->state_.AddIn(edge, input, 0);
  }

  std::string err;
  for (const auto& output : outputs) {
    if (!pimpl_->state_.AddOut(edge, output, 0, &err)) {
      throw std::runtime_error("Failed to add output '" + output + "': " + err);
    }
  }
}

std::vector<std::string> DyGraph::get_dependencies(
    const std::string& target) const {
  std::vector<std::string> deps;
  Node* node = pimpl_->state_.LookupNode(target);

  if (node && node->in_edge()) {
    for (Node* input : node->in_edge()->inputs_) {
      deps.push_back(input->path());
    }
  }

  return deps;
}

void DyGraph::clear() {
  // Reset build flags only - nodes/edges accumulate (pile-up strategy)
  pimpl_->state_.Reset();
}

void DyGraph::reset() {
  // Complete reset - clean slate
  pimpl_ = std::make_unique<Impl>();
}

void DyGraph::build(const std::string& target) {
  // Verify target exists
  Node* target_node = pimpl_->state_.LookupNode(target);
  if (!target_node) {
    throw std::runtime_error("Target not found: " + target);
  }

  // Setup build config
  BuildConfig config;
  config.verbosity = BuildConfig::NORMAL;
  config.parallelism = 1;
  config.failures_allowed = 1;

  RealDiskInterface disk_interface;
  BuildLog build_log;
  DepsLog deps_log;
  std::unique_ptr<Status> status(Status::factory(config));

  // Load existing build history (ignore errors)
  std::string err;
  build_log.Load(".ninja_log", &err);
  deps_log.Load(".ninja_deps", &pimpl_->state_, &err);

  // Create builder with our State directly
  Builder builder(&pimpl_->state_, config, &build_log, &deps_log,
                  &disk_interface, status.get(), 0);

  if (!builder.AddTarget(target_node, &err)) {
    throw std::runtime_error("Failed to add target: " + err);
  }

  if (builder.AlreadyUpToDate()) {
    std::cout << "ninja: Target '" << target << "' is up to date." << std::endl;
    return;
  }

  std::cout << "ninja: Building target '" << target << "'..." << std::endl;
  ExitStatus result = builder.Build(&err);

  if (result != ExitSuccess) {
    throw std::runtime_error("Build failed: " + err);
  }

  std::cout << "ninja: Build completed successfully!" << std::endl;
}

std::string DyGraph::generate_graphviz(
    const std::vector<std::string>& targets) const {
  // Use ninja's actual GraphViz implementation with stdout redirection
  std::ostringstream output;
  std::streambuf* orig_cout = std::cout.rdbuf();
  std::cout.rdbuf(output.rdbuf());

  try {
    RealDiskInterface disk_interface;
    GraphViz graph(&pimpl_->state_, &disk_interface);
    graph.Start();

    if (targets.empty()) {
      // Add all output nodes if no specific targets
      for (Edge* edge : pimpl_->state_.edges_) {
        for (Node* output : edge->outputs_) {
          graph.AddTarget(output);
        }
      }
    } else {
      // Add specific targets
      for (const std::string& target : targets) {
        Node* node = pimpl_->state_.LookupNode(target);
        if (node) {
          graph.AddTarget(node);
        }
      }
    }

    graph.Finish();

    // Restore stdout
    std::cout.rdbuf(orig_cout);
    return output.str();

  } catch (...) {
    std::cout.rdbuf(orig_cout);
    throw;
  }
}

void DyGraph::export_graph_png(const std::string& filename,
                               const std::vector<std::string>& targets) const {
  // Generate GraphViz dot content and save to temporary file, then pipe to dot
  // This mimics: ninja -t graph > temp.dot && dot -Tpng temp.dot -o<filename>
  std::string dot_content = generate_graphviz(targets);

  std::string temp_dot =
      "/tmp/dygraph_" + std::to_string(std::time(nullptr)) + ".dot";

  // Write dot content to temporary file
  {
    std::ofstream dot_file(temp_dot);
    if (!dot_file) {
      throw std::runtime_error("Failed to create temporary dot file");
    }
    dot_file << dot_content;
  }

  // Convert to PNG using dot command
  std::string cmd = "dot -Tpng " + temp_dot + " -o" + filename;
  int result = std::system(cmd.c_str());

  // Clean up temporary file
  std::remove(temp_dot.c_str());

  if (result != 0) {
    throw std::runtime_error(
        "Failed to generate PNG. Is graphviz installed? Try: brew install "
        "graphviz");
  }

  std::cout << "Graph visualization saved to: " << filename << std::endl;
}

} // namespace dy_ninja_graph
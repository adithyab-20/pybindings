#pragma once
#include <memory>
#include <string>
#include <vector>

namespace dy_ninja_graph {

/**
 * @brief Dynamic ninja graph for runtime build rule manipulation
 *
 * Provides a clean C++ interface to ninja's dependency graph operations,
 * enabling dynamic creation of build rules and dependencies at runtime.
 * Uses pile-up strategy for fast iteration.
 *
 * @example
 * ```cpp
 * DyGraph graph;
 * graph.add_rule("compile", "gcc -c $in -o $out");
 *
 * // Fast development loop
 * for (auto& experiment : experiments) {
 *     graph.clear();  // Reset build flags
 *     graph.add_edge(experiment.files, experiment.output, "compile");
 *     graph.build(experiment.output);
 * }
 *

 * ```
 */
class DyGraph {
 public:
  DyGraph();
  ~DyGraph();

  // Disable copy semantics to avoid ninja state issues
  DyGraph(const DyGraph&) = delete;
  DyGraph& operator=(const DyGraph&) = delete;

  // Core operations

  /** @brief Add a build rule with command template */
  void add_rule(const std::string& name, const std::string& command);

  /** @brief Add dependency edge between files using a rule */
  void add_edge(const std::vector<std::string>& inputs,
                const std::vector<std::string>& outputs,
                const std::string& rule_name);

  // Queries

  /** @brief Get direct dependencies of a target */
  std::vector<std::string> get_dependencies(const std::string& target) const;

  // State management

  /** @brief Reset build flags (nodes/edges accumulate) */
  void clear();

  /** @brief Complete reset - clean slate (use if memory becomes issue) */
  void reset();

  // Build execution

  /** @brief Build the specified target using ninja's engine */
  void build(const std::string& target);

  /// Generate GraphViz dot format for visualization
  std::string generate_graphviz(
      const std::vector<std::string>& targets = {}) const;

  /// Export graph visualization to PNG (requires graphviz installed)
  void export_graph_png(const std::string& filename,
                        const std::vector<std::string>& targets = {}) const;

 private:
  class Impl;
  std::unique_ptr<Impl> pimpl_;
};

} // namespace dy_ninja_graph
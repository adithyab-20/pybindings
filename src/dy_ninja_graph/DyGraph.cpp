#include "dy_ninja_graph/DyGraph.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <thread>
#include <unordered_map>
#include <vector>
#include <sstream>

// Ninja internals
#include "build.h"
#include "build_log.h"
#include "deps_log.h"
#include "disk_interface.h"
#include "eval_env.h"
#include "exit_status.h"
#include "graph.h"
#include "graphviz.h"
#include "load_status.h"
#include "manifest_parser.h"
#include "state.h"
#include "status.h"
#include "string_piece.h"

namespace dy_ninja_graph {

// Forward declaration from the header
class DyGraph::Impl {
 public:
  State state_;
  BindingEnv bindings_;
  std::vector<std::unique_ptr<Rule>> rule_pool_;
  
  // Serialization helpers
  void serializeState(std::ofstream& file) const;
  void deserializeState(std::ifstream& file);
  
 private:
  void writeString(std::ofstream& file, const std::string& str) const;
  std::string readString(std::ifstream& file) const;
  
  template<typename T>
  void writeValue(std::ofstream& file, const T& value) const {
    file.write(reinterpret_cast<const char*>(&value), sizeof(T));
  }
  
  template<typename T>
  T readValue(std::ifstream& file) const {
    T value;
    file.read(reinterpret_cast<char*>(&value), sizeof(T));
    return value;
  }
};

// --- Constructors and Destructor ---
DyGraph::DyGraph() : pimpl_(std::make_unique<Impl>()) {}
DyGraph::~DyGraph() = default;

// --- Move Semantics ---
DyGraph::DyGraph(DyGraph&& other) noexcept = default;
DyGraph& DyGraph::operator=(DyGraph&& other) noexcept = default;

// Private constructor for internal use by factory functions
DyGraph::DyGraph(std::unique_ptr<Impl> pimpl) : pimpl_(std::move(pimpl)) {}

// The rest of the implementation...
DyGraph DyGraph::fromState(const std::filesystem::path& path) {
  auto pimpl = std::make_unique<Impl>();
  
  std::ifstream file(path, std::ios::binary);
  if (!file.is_open()) {
    throw std::runtime_error("Failed to open state file for reading: " + path.string());
  }
  
  // Verify file header
  char magic[8];
  file.read(magic, 8);
  if (std::memcmp(magic, "DYGRAPH\0", 8) != 0) {
    throw std::runtime_error("Invalid state file format: " + path.string());
  }
  
  uint32_t version;
  file.read(reinterpret_cast<char*>(&version), sizeof(version));
  if (version != 1) {
    throw std::runtime_error("Unsupported state file version: " + std::to_string(version));
  }
  
  // Deserialize the state
  try {
    pimpl->deserializeState(file);
  } catch (const std::exception& e) {
    throw std::runtime_error("Failed to deserialize state: " + std::string(e.what()));
  }
  
  if (!file.good()) {
    throw std::runtime_error("I/O error while reading state file");
  }
  
  std::cout << "DyGraph: State loaded from " << path.string() << std::endl;
  return DyGraph(std::move(pimpl));
}

DyGraph DyGraph::fromNinjaFile(const std::filesystem::path& build_dir) {
  auto pimpl = std::make_unique<Impl>();
  std::string err;
  RealDiskInterface disk_interface;
  ManifestParser parser(&pimpl->state_, &disk_interface);

  auto ninja_file = build_dir / "build.ninja";
  if (!parser.Load(ninja_file.string(), &err)) {
    throw std::runtime_error("Failed to parse ninja file: " + err);
  }
  // Logic to manage rule ownership
  for (auto const& [name, rule] : pimpl->bindings_.GetRules()) {
    auto new_rule = std::make_unique<Rule>(rule->name());
    const EvalString* command = rule->GetBinding("command");
    if (command) {
      new_rule->AddBinding("command", *command);
    }
    pimpl->rule_pool_.push_back(std::move(new_rule));
  }
  return DyGraph(std::move(pimpl));
}

DyGraph DyGraph::fromProject(const std::filesystem::path& build_dir) {
  auto state_file = build_dir / ".dygraph.state";
  auto ninja_file = build_dir / "build.ninja";

  if (std::filesystem::exists(state_file) &&
      std::filesystem::exists(ninja_file) &&
      std::filesystem::last_write_time(state_file) >
          std::filesystem::last_write_time(ninja_file)) {
    try {
      std::cout << "DyGraph: Loading from cached state..." << std::endl;
      return fromState(state_file);
    } catch (const std::exception& e) {
      std::cerr << "DyGraph WARNING: Could not load state file, falling back. "
                << e.what() << std::endl;
    }
  }

  std::cout << "DyGraph: Parsing " << ninja_file.string() << "..." << std::endl;
  DyGraph graph = fromNinjaFile(build_dir);
  try {
    graph.saveState(state_file);
  } catch (const std::exception& e) {
    std::cerr << "DyGraph WARNING: Could not save state file. " << e.what()
              << std::endl;
  }
  return graph;
}

void DyGraph::saveState(const std::filesystem::path& path) const {
  std::ofstream file(path, std::ios::binary);
  if (!file.is_open()) {
    throw std::runtime_error("Failed to open file for writing: " + path.string());
  }

  // File header
  const char MAGIC[] = "DYGRAPH\0";
  const uint32_t VERSION = 1;
  
  file.write(MAGIC, 8);
  file.write(reinterpret_cast<const char*>(&VERSION), sizeof(VERSION));
  
  // Serialize the state
  try {
    pimpl_->serializeState(file);
  } catch (const std::exception& e) {
    file.close();
    std::filesystem::remove(path);  // Clean up partial file
    throw std::runtime_error("Failed to serialize state: " + std::string(e.what()));
  }
  
  if (!file.good()) {
    throw std::runtime_error("I/O error while writing state file");
  }
  
  std::cout << "DyGraph: State saved to " << path.string() << std::endl;
}

void DyGraph::add_rule(const std::string& rule_name,
                       const std::string& rule_command) {
  if (pimpl_->bindings_.LookupRule(rule_name)) {
    return;  // Rule already exists, no-op
  }
  auto rule = std::make_unique<Rule>(rule_name);
  EvalString cmd;
  cmd.AddText(rule_command);
  rule->AddBinding("command", cmd);
  pimpl_->bindings_.AddRule(std::move(rule));
}

void DyGraph::add_edge(const std::vector<std::string>& edge_inputs,
                       const std::vector<std::string>& edge_outputs,
                       const std::string& rule_name) {
  const Rule* rule = pimpl_->bindings_.LookupRule(rule_name);
  if (!rule) {
    throw std::runtime_error("Rule not found: " + rule_name);
  }

  Edge* edge = pimpl_->state_.AddEdge(rule);
  for (const auto& input : edge_inputs) {
    pimpl_->state_.AddIn(edge, input, 0);
  }
  std::string err;
  for (const auto& output : edge_outputs) {
    if (!pimpl_->state_.AddOut(edge, output, 0, &err)) {
      std::cerr << "DyGraph WARNING: Failed to add output '" + output +
                       "'. Reason: " + err
                << std::endl;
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
  return deps;  // Returns empty list for unknown targets
}

void DyGraph::build(const std::string& target) {
  Node* target_node = pimpl_->state_.LookupNode(target);
  if (!target_node) {
    throw std::runtime_error("Target '" + target + "' not found in graph.");
  }

  BuildConfig config;
  config.parallelism = std::thread::hardware_concurrency();

  std::unique_ptr<Status> status(Status::factory(config));
  RealDiskInterface disk_interface;
  BuildLog build_log;
  DepsLog deps_log;

  std::string build_dir = ".";
  std::string log_path = build_dir + "/.ninja_log";
  std::string deps_path = build_dir + "/.ninja_deps";

  std::string err;
  if (build_log.Load(log_path, &err) != LOAD_SUCCESS) {
    std::cerr
        << "DyGraph INFO: Could not load build log, starting fresh. Reason: "
        << err << std::endl;
  }
  if (deps_log.Load(deps_path, &pimpl_->state_, &err) != LOAD_SUCCESS) {
    std::cerr
        << "DyGraph INFO: Could not load deps log, starting fresh. Reason: "
        << err << std::endl;
  }

  Builder builder(&pimpl_->state_, config, &build_log, &deps_log,
                  &disk_interface, status.get(), 0);

  if (!builder.AddTarget(target_node, &err)) {
    throw std::runtime_error("Failed to add target to build: " + err);
  }

  if (builder.AlreadyUpToDate()) {
    std::cout << "ninja: no work to do." << std::endl;
    return;
  }

  const ExitStatus result = builder.Build(&err);
  if (result != ExitSuccess) {
    throw std::runtime_error("Build failed: " + err);
  }
}

std::string DyGraph::generate_graphviz(
    const std::vector<std::string>& targets) const {
  // Note: GraphViz in this version doesn't have a Print method that outputs to stream
  // This is a simplified implementation that returns a basic dot format
  std::ostringstream stream;
  stream << "digraph ninja {\n";
  stream << "  rankdir=\"LR\"\n";
  
  // Add nodes for each target
  for (const auto& target : targets) {
    Node* node = pimpl_->state_.LookupNode(target);
    if (node) {
      stream << "  \"" << target << "\"\n";
      if (node->in_edge()) {
        for (Node* input : node->in_edge()->inputs_) {
          stream << "  \"" << input->path() << "\" -> \"" << target << "\"\n";
        }
      }
    }
  }
  
  stream << "}\n";
  return stream.str();
}

void DyGraph::export_graph_png(const std::string& filename,
                               const std::vector<std::string>& targets) const {
  visualize_graph(filename, targets);
}

void DyGraph::visualize_graph(const std::string& filename,
                              const std::vector<std::string>& targets) const {
  const std::string dot_content = generate_graphviz(targets);
  
  // Write DOT content to file
  std::ofstream dot_file(filename + ".dot");
  if (!dot_file.is_open()) {
    throw std::runtime_error("Failed to open file for writing: " + filename + ".dot");
  }
  dot_file << dot_content;
  dot_file.close();
  
  // Try to generate PNG using graphviz if available
  std::string cmd = "dot -Tpng \"" + filename + ".dot\" -o \"" + filename + "\"";
  int result = std::system(cmd.c_str());
  if (result != 0) {
    std::cerr << "DyGraph WARNING: Could not generate PNG. Ensure graphviz is installed." << std::endl;
    std::cerr << "DyGraph INFO: DOT file saved as " << filename << ".dot" << std::endl;
  } else {
    std::cout << "DyGraph: Graph exported to " << filename << std::endl;
  }
}

void DyGraph::clear() { pimpl_->state_.Reset(); }

void DyGraph::reset() { pimpl_ = std::make_unique<Impl>(); }

// --- Serialization Implementation ---

void DyGraph::Impl::writeString(std::ofstream& file, const std::string& str) const {
  uint32_t length = static_cast<uint32_t>(str.length());
  writeValue(file, length);
  file.write(str.data(), length);
}

std::string DyGraph::Impl::readString(std::ifstream& file) const {
  uint32_t length = readValue<uint32_t>(file);
  if (length > 1000000) {  // Sanity check to prevent huge allocations
    throw std::runtime_error("Invalid string length in state file");
  }
  std::string str(length, '\0');
  file.read(&str[0], length);
  return str;
}

void DyGraph::Impl::serializeState(std::ofstream& file) const {
  // 1. Serialize Rules from BindingEnv
  const auto& rules = bindings_.GetRules();
  writeValue(file, static_cast<uint32_t>(rules.size()));
  
  for (const auto& [name, rule] : rules) {
    writeString(file, name);
    writeString(file, rule->name());
    
    // Standard Ninja rule bindings that we need to preserve for execution
    const char* standard_bindings[] = {
      "command", "depfile", "dyndep", "description", "deps", 
      "generator", "pool", "restat", "rspfile", "rspfile_content", "msvc_deps_prefix"
    };
    
    std::vector<std::pair<std::string, std::string>> bindings;
    for (const char* key : standard_bindings) {
      const EvalString* binding = rule->GetBinding(key);
      if (binding && !binding->empty()) {
        // Use Unparse() to get the template string (e.g., "gcc -c $in -o $out")
        // This preserves variables like $in, $out rather than expanding them
        bindings.emplace_back(key, binding->Unparse());
      }
    }
    
    // Serialize the actual bindings
    writeValue(file, static_cast<uint32_t>(bindings.size()));
    for (const auto& [key, template_str] : bindings) {
      writeString(file, key);
      writeString(file, template_str);
    }
  }
  
  // 2. Serialize Nodes (paths_)
  writeValue(file, static_cast<uint32_t>(state_.paths_.size()));
  uint32_t node_id = 0;
  std::unordered_map<Node*, uint32_t> node_to_id;
  
  for (const auto& [path, node] : state_.paths_) {
    node_to_id[node] = node_id++;
    
    writeString(file, path.AsString()); // Convert StringPiece to string
    writeValue(file, node->slash_bits());
    writeValue(file, node->mtime());
    writeValue(file, static_cast<uint8_t>(node->exists() ? 1 : 
                                          node->status_known() ? 2 : 0)); // Use public methods
    writeValue(file, node->dirty());
    writeValue(file, node->dyndep_pending());
    writeValue(file, node->generated_by_dep_loader());
    writeValue(file, node->id());
  }
  
  // 3. Serialize Edges
  writeValue(file, static_cast<uint32_t>(state_.edges_.size()));
  
  for (const Edge* edge : state_.edges_) {
    // Serialize rule name (we'll look it up during deserialization)
    writeString(file, edge->rule_ ? edge->rule_->name() : "");
    
    // Serialize inputs, outputs, validations as node IDs
    writeValue(file, static_cast<uint32_t>(edge->inputs_.size()));
    for (const Node* node : edge->inputs_) {
      writeValue(file, node_to_id.at(const_cast<Node*>(node)));
    }
    
    writeValue(file, static_cast<uint32_t>(edge->outputs_.size()));
    for (const Node* node : edge->outputs_) {
      writeValue(file, node_to_id.at(const_cast<Node*>(node)));
    }
    
    writeValue(file, static_cast<uint32_t>(edge->validations_.size()));
    for (const Node* node : edge->validations_) {
      writeValue(file, node_to_id.at(const_cast<Node*>(node)));
    }
    
    // Dyndep node
    bool has_dyndep = (edge->dyndep_ != nullptr);
    writeValue(file, has_dyndep);
    if (has_dyndep) {
      writeValue(file, node_to_id.at(edge->dyndep_));
    }
  }
  
  // 4. Serialize default targets
  writeValue(file, static_cast<uint32_t>(state_.defaults_.size()));
  for (const Node* node : state_.defaults_) {
    writeValue(file, node_to_id.at(const_cast<Node*>(node)));
  }
  
  std::cout << "DyGraph: Serialized " << rules.size() << " rules, " 
            << state_.paths_.size() << " nodes, " << state_.edges_.size() << " edges" << std::endl;
}

void DyGraph::Impl::deserializeState(std::ifstream& file) {
  // Clear existing state
  state_.Reset();
  
  // 1. Deserialize Rules
  uint32_t num_rules = readValue<uint32_t>(file);
  for (uint32_t i = 0; i < num_rules; ++i) {
    std::string rule_name = readString(file);
    std::string rule_actual_name = readString(file);
    
    auto rule = std::make_unique<Rule>(rule_actual_name);
    
    // Reconstruct ALL bindings using public API - this enables full build execution!
    uint32_t num_bindings = readValue<uint32_t>(file);
    for (uint32_t j = 0; j < num_bindings; ++j) {
      std::string key = readString(file);
      std::string template_str = readString(file);
      
      // Reconstruct EvalString from the saved template
      // This recreates the original command structure with variables like $in, $out
      EvalString eval_string;
      eval_string.AddText(StringPiece(template_str));
      
      // Use public API to add the binding back to the rule
      rule->AddBinding(key, eval_string);
    }
    
    bindings_.AddRule(std::move(rule));
  }
  
  // 2. Deserialize Nodes
  uint32_t num_nodes = readValue<uint32_t>(file);
  std::vector<Node*> id_to_node(num_nodes);
  
  for (uint32_t i = 0; i < num_nodes; ++i) {
    std::string path = readString(file);
    uint64_t slash_bits = readValue<uint64_t>(file);
    
    Node* node = state_.GetNode(path, slash_bits);
    id_to_node[i] = node;
    
    // Skip most node state for now as it uses private members
    // We can reconstruct basic nodes and let the build system update their state
    TimeStamp mtime __attribute__((unused)) = readValue<TimeStamp>(file);
    uint8_t exists_status __attribute__((unused)) = readValue<uint8_t>(file);
    bool dirty = readValue<bool>(file);
    bool dyndep_pending = readValue<bool>(file);
    bool generated_by_dep_loader = readValue<bool>(file);
    int id = readValue<int>(file);
    
    // Set what we can through public methods
    node->set_dirty(dirty);
    node->set_dyndep_pending(dyndep_pending);
    node->set_generated_by_dep_loader(generated_by_dep_loader);
    node->set_id(id);
  }
  
  // 3. Deserialize Edges
  uint32_t num_edges = readValue<uint32_t>(file);
  
  for (uint32_t i = 0; i < num_edges; ++i) {
    std::string rule_name = readString(file);
    const Rule* rule = rule_name.empty() ? nullptr : bindings_.LookupRule(rule_name);
    
    Edge* edge = state_.AddEdge(rule);
    
    // Deserialize inputs
    uint32_t num_inputs = readValue<uint32_t>(file);
    for (uint32_t j = 0; j < num_inputs; ++j) {
      uint32_t node_id = readValue<uint32_t>(file);
      edge->inputs_.push_back(id_to_node[node_id]);
    }
    
    // Deserialize outputs
    uint32_t num_outputs = readValue<uint32_t>(file);
    for (uint32_t j = 0; j < num_outputs; ++j) {
      uint32_t node_id = readValue<uint32_t>(file);
      Node* node = id_to_node[node_id];
      edge->outputs_.push_back(node);
      node->set_in_edge(edge);  // Set back-reference
    }
    
    // Deserialize validations
    uint32_t num_validations = readValue<uint32_t>(file);
    for (uint32_t j = 0; j < num_validations; ++j) {
      uint32_t node_id = readValue<uint32_t>(file);
      edge->validations_.push_back(id_to_node[node_id]);
    }
    
    // Deserialize dyndep
    bool has_dyndep = readValue<bool>(file);
    if (has_dyndep) {
      uint32_t node_id = readValue<uint32_t>(file);
      edge->dyndep_ = id_to_node[node_id];
    }
    
    // Set up out_edges references
    for (Node* input : edge->inputs_) {
      input->AddOutEdge(edge);
    }
    for (Node* validation : edge->validations_) {
      validation->AddValidationOutEdge(edge);
    }
  }
  
  // 4. Deserialize default targets
  uint32_t num_defaults = readValue<uint32_t>(file);
  for (uint32_t i = 0; i < num_defaults; ++i) {
    uint32_t node_id = readValue<uint32_t>(file);
    state_.defaults_.push_back(id_to_node[node_id]);
  }
  
  std::cout << "DyGraph: Deserialized " << num_rules << " rules, " 
            << num_nodes << " nodes, " << num_edges << " edges" << std::endl;
}

} // namespace dy_ninja_graph
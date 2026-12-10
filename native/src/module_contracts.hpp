#pragma once

#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace shuttle {

// Ordered weakest to strongest: a declaration may sit at or below its ceiling.
enum class ContractStatus { unimplemented, data_only, partial, implemented };

// What the client can actually do with a shipped module tag.
struct ContractRule {
    std::string handler;               // empty when nothing consumes the tag
    std::vector<std::string> activations;
    std::vector<std::string> fields;   // every field the handler reads
    ContractStatus ceiling{ContractStatus::unimplemented};
};

const std::map<std::string, ContractRule>& contractRules();
ContractStatus parseContractStatus(const std::string& value);
bool statusWithin(ContractStatus value, ContractStatus ceiling);

}  // namespace shuttle

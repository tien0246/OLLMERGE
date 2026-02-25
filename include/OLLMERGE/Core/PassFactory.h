#ifndef OLLMERGE_CORE_PASS_FACTORY_H
#define OLLMERGE_CORE_PASS_FACTORY_H

#include "OLLMERGE/Core/ObfuscationPass.h"

#include <functional>
#include <map>
#include <memory>
#include <string>

namespace ollmerge {

class PassFactory {
public:
  using PassCreator = std::function<std::unique_ptr<ObfuscationPass>()>;

  static PassFactory &instance();

  void registerPass(const std::string &Name, PassCreator Creator);
  std::unique_ptr<ObfuscationPass> createPass(const std::string &Name) const;

private:
  PassFactory() = default;
  std::map<std::string, PassCreator> Creators;
};

} // namespace ollmerge

#endif // OLLMERGE_CORE_PASS_FACTORY_H
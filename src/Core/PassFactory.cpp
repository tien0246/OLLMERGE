#include "OLLMERGE/Core/PassFactory.h"

namespace ollmerge {

PassFactory &PassFactory::instance() {
  static PassFactory Factory;
  return Factory;
}

void PassFactory::registerPass(const std::string &Name, PassCreator Creator) { Creators[Name] = std::move(Creator); }

std::unique_ptr<ObfuscationPass> PassFactory::createPass(const std::string &Name) const {
  std::map<std::string, PassCreator>::const_iterator It = Creators.find(Name);
  if (It == Creators.end()) {
    return nullptr;
  }
  return It->second();
}

} // namespace ollmerge

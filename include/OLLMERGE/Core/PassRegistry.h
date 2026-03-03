#ifndef OLLMERGE_CORE_PASS_REGISTRY_H
#define OLLMERGE_CORE_PASS_REGISTRY_H

#include "OLLMERGE/Core/PassFactory.h"

#include <memory>

#define OLLMERGE_REGISTER_PASS(PassClass, PassName) \
  namespace { \
  [[maybe_unused]] const bool PassClass##Registered = []() { \
    ::ollmerge::PassFactory::instance().registerPass( \
        PassName, \
        []() -> std::unique_ptr<::ollmerge::ObfuscationPass> { \
          return std::make_unique<::ollmerge::PassClass>(); \
        }); \
    return true; \
  }(); \
  }

#endif // OLLMERGE_CORE_PASS_REGISTRY_H

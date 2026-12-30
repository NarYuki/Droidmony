#include "../drivers/gpu_backend.h"

#include <cstring>
#include <iostream>

namespace {

using msh_gpu::Backend;

const char* backend_name(Backend backend) {
  switch (backend) {
    case Backend::Unsupported:
      return "Unsupported";
    case Backend::Turnip:
      return "Turnip";
    case Backend::Android:
      return "Android";
    case Backend::Lavapipe:
      return "Lavapipe";
    case Backend::PanVK:
      return "PanVK";
  }
  return "Unknown";
}

struct SelectCase {
  bool kgsl;
  bool software_installed;
  Backend expected;
};

struct LibraryCase {
  Backend backend;
  const char* expected;
};

bool strings_equal(const char* actual, const char* expected) {
  if (actual == nullptr || expected == nullptr) {
    return actual == expected;
  }
  return std::strcmp(actual, expected) == 0;
}

const char* format_cstr(const char* value) {
  return value == nullptr ? "nullptr" : value;
}

}  // namespace

int main() {
  int failures = 0;
  static_assert(msh_gpu::select(false, true, true) == Backend::Android);
  static_assert(msh_gpu::select(true, true, true) == Backend::Turnip);
  static_assert(msh_gpu::select(false, false, false, true) == Backend::PanVK);
  static_assert(msh_gpu::select(false, true, true, true) == Backend::Android);
  static_assert(msh_gpu::select(false, true, false, true) == Backend::Lavapipe);
  static_assert(msh_gpu::strictPresentation(Backend::Android));
  static_assert(msh_gpu::strictPresentation(Backend::Lavapipe));
  static_assert(!msh_gpu::strictPresentation(Backend::Turnip));
  static_assert(!msh_gpu::strictPresentation(Backend::PanVK));

  constexpr SelectCase kSelectCases[] = {
      {false, false, Backend::Unsupported},
      {false, true, Backend::Lavapipe},
      {true, false, Backend::Turnip},
      {true, true, Backend::Turnip},
  };

  for (const auto& tc : kSelectCases) {
    const Backend actual = msh_gpu::select(tc.kgsl, tc.software_installed);
    if (actual != tc.expected) {
      std::cerr << "[FAIL] select(kgsl=" << std::boolalpha << tc.kgsl
                << ", software_installed=" << tc.software_installed
                << "): expected " << backend_name(tc.expected)
                << ", got " << backend_name(actual) << '\n';
      ++failures;
    }
  }

  constexpr LibraryCase kLibraryCases[] = {
      {Backend::Turnip, "/vendor/lib64/passthrough/vulkan.tu.so"},
      {Backend::Lavapipe, "/vendor/lib64/passthrough/vulkan.lvp.so"},
      {Backend::Android, "/vendor/lib64/passthrough/vulkan.g4.so"},
      {Backend::PanVK, "/vendor/lib64/passthrough/vulkan.mali.so"},
      {Backend::Unsupported, nullptr},
  };

  for (const auto& tc : kLibraryCases) {
    const char* actual = msh_gpu::library(tc.backend);
    if (!strings_equal(actual, tc.expected)) {
      std::cerr << "[FAIL] library(" << backend_name(tc.backend)
                << "): expected " << format_cstr(tc.expected)
                << ", got " << format_cstr(actual) << '\n';
      ++failures;
    }
  }

  return failures == 0 ? 0 : 1;
}

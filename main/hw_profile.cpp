// hw_profile.cpp - board profile table and compile-time selection (see header).
#include "hw_profile.h"
#include "sdkconfig.h"

namespace HwProfile {

static const Info PROFILES[] = {
    {Id::P4_43, "P4_43", 480, 800, true, true, true, false, true,
     32u * 1024 * 1024, 32u * 1024 * 1024, 32u * 1024 * 1024, 2u * 1024 * 1024, false, 192,
     56208, 93680},
};

Id activeId() { return Id::P4_43; }

const Info &get(Id id) { return PROFILES[(int)id]; }

const Info &active() { return get(activeId()); }

}  // namespace HwProfile

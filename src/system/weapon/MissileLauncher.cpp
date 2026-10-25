#include "MissileLauncher.h"

MissileLauncher::MissileLauncher(float cooldown_s, int ownerType)
    : m_cooldown(cooldown_s), m_ownerType(ownerType)
{
    if (m_cooldown < 0.001f) m_cooldown = 0.001f;
}

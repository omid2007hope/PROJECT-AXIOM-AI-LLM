#ifndef CORE_INCLUDE_MODELING_HPP
#define CORE_INCLUDE_MODELING_HPP

#include <cstdint>
#include <string_view>

class Modeling
{
public:
	// Computes total transformer parameter count for the active training profile
	static uint64_t estimate(std::string_view ingested_text);
};

#endif // CORE_INCLUDE_MODELING_HPP

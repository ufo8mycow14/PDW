#ifndef PDW_MOBITEX_BASE_ID_H
#define PDW_MOBITEX_BASE_ID_H

#include <cstring>
#include <istream>
#include <limits>

namespace pdw { namespace legacy {

inline void ReadBaseName(std::istream& input, const char* code, char (&name)[128])
{
	name[0] = '\0';
	if (!code || std::strlen(code) != 4) return;
	char line[128] = {};
	while (input.good())
	{
		input.getline(line, sizeof(line));
		if (input.bad()) return;
		if (input.fail() && !input.eof())
		{
			input.clear();
			input.ignore((std::numeric_limits<std::streamsize>::max)(), '\n');
		}
		const std::size_t length = std::strcspn(line, "\r\n");
		if (length <= 5 || line[0] == '#' || std::memcmp(line, code, 4) != 0) continue;
		std::memcpy(name, line + 5, length - 5);
		name[length - 5] = '\0';
		return;
	}
}

} }

#endif

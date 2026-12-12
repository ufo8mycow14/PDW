#ifndef PDW_RECEIVER_FREQUENCY_H
#define PDW_RECEIVER_FREQUENCY_H

namespace pdw { namespace signal {

constexpr bool ValidFrequency(unsigned int frequency)
{
	return frequency >= 100000u && frequency <= 2000000000u;
}

inline unsigned int ReadFrequency(const char* text)
{
	unsigned int value = 0;
	for (unsigned int index = 0; text[index]; ++index)
	{
		if (index >= 10 || text[index] < '0' || text[index] > '9') return 0;
		const unsigned int digit = static_cast<unsigned int>(text[index] - '0');
		if (value > (2000000000u - digit) / 10u) return 0;
		value = value * 10u + digit;
	}
	return ValidFrequency(value) ? value : 0;
}

} }
#endif

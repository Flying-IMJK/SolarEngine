#include "UID.h"
#include "Runtime/Core/Types/Strings/String.h"
#include "Runtime/Core/Types/Strings/StringView.h"

namespace SE
{

	UID UID::Empty;

	String UID::ToString() const
	{
		return ToString(FormatType::N);
	}

	String UID::ToString(FormatType format) const
	{
		switch (format)
		{
		case FormatType::N:
			return String::Format(SE_TEXT("{:0>8x}{:0>8x}{:0>8x}{:0>8x}"), A, B, C, D);
		case FormatType::B:
			return String::Format(SE_TEXT("{{{:0>8x}-{:0>4x}-{:0>4x}-{:0>4x}-{:0>4x}{:0>8x}}}"), A, B >> 16, B & 0xFFFF, C >> 16, C & 0xFFFF, D);
		case FormatType::P:
			return String::Format(SE_TEXT("({:0>8x}-{:0>4x}-{:0>4x}-{:0>4x}-{:0>4x}{:0>8x})"), A, B >> 16, B & 0xFFFF, C >> 16, C & 0xFFFF, D);
		default:
			return String::Format(SE_TEXT("{:0>8x}-{:0>4x}-{:0>4x}-{:0>4x}-{:0>4x}{:0>8x}"), A, B >> 16, B & 0xFFFF, C >> 16, C & 0xFFFF, D);
		}
	}

	template<typename CharType>
	inline void UUIDToString(const CharType* cachedGuidDigits, CharType* buffer, const UID& value, UID::FormatType format)
	{
		switch (format)
		{
		case UID::FormatType::N:
		{
			for (int32 i = 0; i < 32; i++)
				buffer[i] = '0';
			buffer[32] = 0;
			uint32 n = value.A;
			CharType* p = buffer + 7;
			do
			{
				*p-- = cachedGuidDigits[(int32)(n & 0xf)];
			} while ((n >>= 4) != 0);
			n = value.B;
			p = buffer + 15;
			do
			{
				*p-- = cachedGuidDigits[(int32)(n & 0xf)];
			} while ((n >>= 4) != 0);
			n = value.C;
			p = buffer + 23;
			do
			{
				*p-- = cachedGuidDigits[(int32)(n & 0xf)];
			} while ((n >>= 4) != 0);
			n = value.D;
			p = buffer + 31;
			do
			{
				*p-- = cachedGuidDigits[(int32)(n & 0xf)];
			} while ((n >>= 4) != 0);
			break;
		}
		case UID::FormatType::B:
			// TODO: impl GuidToString for FormatType::B:
		case UID::FormatType::P:
			// TODO: impl GuidToString for FormatType::P:
		default:
			// TODO: impl GuidToString for FormatType::D:
			LOG_ERROR("UUID", "Missing UUIDToString impl.");
		}
	}

	uint32& UID::operator[](int32 index)
	{
		ENGINE_ASSERT(index >= 0 && index < 4);
		return Values[index];
	}

	const uint32& UID::operator[](int index) const
	{
		ENGINE_ASSERT(index >= 0 && index < 4);
		return Values[index];
	}

	void UID::ToString(char* buffer, FormatType format) const
	{
		const static char* CachedGuidDigits = "0123456789abcdef";
		return UUIDToString<char>(CachedGuidDigits, buffer, *this, format);
	}

	void UID::ToString(Char* buffer, FormatType format) const
	{
		const static Char* CachedGuidDigits = SE_TEXT("0123456789abcdef");
		return UUIDToString<Char>(CachedGuidDigits, buffer, *this, format);
	}

	template<typename CharType>
	inline bool UUIDParse(const CharType* text, int32 length, UID& value)
	{
		if (length == 38)
		{
			const bool braces = text[0] == '{' && text[37] == '}';
			const bool parentheses = text[0] == '(' && text[37] == ')';
			if (!braces && !parentheses)
				return false;
			++text;
			length -= 2;
		}
		if (length != 32 && length != 36)
			return false;

		// String views need not be null-terminated. Collect the 32 digits in N format.
		CharType digits[33] = {};
		int32 index = 0;
		for (int32 i = 0; i < length; i++)
		{
			if (length == 36 && (i == 8 || i == 13 || i == 18 || i == 23))
			{
				if (text[i] != '-')
					return false;
				continue;
			}

			// ParseHex accepts a 0x prefix and stops at embedded nulls.
			if (text[i] == 0 || text[i] == 'x')
				return false;
			digits[index++] = text[i];
		}

		return StringUtils::ParseHex(digits, 8, &value.A) &&
			StringUtils::ParseHex(digits + 8, 8, &value.B) &&
			StringUtils::ParseHex(digits + 16, 8, &value.C) &&
			StringUtils::ParseHex(digits + 24, 8, &value.D);
	}

	bool UID::Parse(const StringView& text, UID& value)
	{
		return UUIDParse(*text, text.Length(), value);
	}

	bool UID::Parse(const StringAnsiView& text, UID& value)
	{
		return UUIDParse(*text, text.Length(), value);
	}

}
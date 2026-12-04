#pragma once
#include "MIData.h"

namespace Frostnux {

	namespace MI {

		class Parser
		{
		public:
			static Record ParseLine(const std::string& line);
		private:
			struct Cursor
			{
				const char* p = nullptr;
				const char* end = nullptr;
				[[nodiscard]] bool eof() const { return p >= end; }
				[[nodiscard]] char peek() const { return eof() ? '\0' : *p; }
				void advance() { if (!eof()) ++p; }
			};

			static void SkipWS(Cursor& c);

			static Value		ParseValue(Cursor& c);
			static std::string	ParseCString(Cursor& c);
			static Value		ParseTuple(Cursor& c);
			static Value		ParseList(Cursor& c);
			static Value		ParseNumberOrIdent(Cursor& c);
		};

	}

}

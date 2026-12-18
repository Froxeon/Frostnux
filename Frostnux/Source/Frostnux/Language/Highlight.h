#pragma once

#include <cstdint>
#include <cstring>
#include <string_view>
#include <vector>

namespace Frostnux::Language
{
	enum class HighlightRole : uint8_t
	{
		Text = 0,
		Keyword,
		Control,
		Type,
		Identifier,
		Function,
		Number,
		String,
		Char,
		Comment,
		Preprocessor,
		Macro,
		Operator,
	};

	struct HighlightSpan
	{
		uint32_t		start = 0;
		uint32_t		length = 0;
		HighlightRole	role = HighlightRole::Text;
	};

	struct HighlightState
	{
		static constexpr uint32_t kInlineBytes = 24;

		uint8_t	kind = 0;
		uint8_t	size = 0;
		uint8_t	data[kInlineBytes] = {};

		[[nodiscard]] bool operator==(const HighlightState& other) const noexcept
		{
			return kind == other.kind
				&& size == other.size
				&& std::memcmp(data, other.data, size) == 0;
		}

		[[nodiscard]] bool operator!=(const HighlightState& other) const noexcept
		{
			return !(*this == other);
		}
	};

	template <typename T>
	void WriteHighlightState(HighlightState& state, uint8_t kind, const T& value) noexcept
	{
		static_assert(sizeof(T) <= HighlightState::kInlineBytes, "highlight state exceeds inline storage");

		state.kind = kind;
		state.size = static_cast<uint8_t>(sizeof(T));
		std::memcpy(state.data, &value, sizeof(T));
	}

	template <typename T>
	[[nodiscard]] bool ReadHighlightState(const HighlightState& state, uint8_t kind, T& value) noexcept
	{
		if (state.kind != kind || state.size != sizeof(T))
			return false;

		std::memcpy(&value, state.data, sizeof(T));
		return true;
	}
}
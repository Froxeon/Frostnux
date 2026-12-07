#pragma once
#include <string>

namespace Frostnux {

	struct EditorFileState
	{
		std::string	path;
		int			line = 1;
		int			col = 1;
		int			anchorLine = 1;
		int			anchorCol = 1;
		int			desiredCol = 0;
		double		scrollX = 0.0;
		double		scrollY = 0.0;
	};

}
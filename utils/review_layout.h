#ifndef PDW_REVIEW_LAYOUT_H
#define PDW_REVIEW_LAYOUT_H

#include <windows.h>
#include <algorithm>

namespace pdw { namespace display {

class ReviewLayout
{
	HWND dialog_;
	int extraWidth_, extraHeight_;

public:
	ReviewLayout(HWND dialog, int width, int height) : dialog_(dialog)
	{
		RECT client{}, original{0, 0, width, height};
		GetClientRect(dialog_, &client);
		MapDialogRect(dialog_, &original);
		extraWidth_ = (std::max)(0L, client.right - original.right);
		extraHeight_ = (std::max)(0L, client.bottom - original.bottom);
	}

	static void Minimum(HWND dialog, LPARAM parameter, int width, int height)
	{
		RECT bounds{0, 0, width, height};
		MapDialogRect(dialog, &bounds);
		AdjustWindowRectEx(&bounds, GetWindowLong(dialog, GWL_STYLE), FALSE, GetWindowLong(dialog, GWL_EXSTYLE));
		auto limits = reinterpret_cast<MINMAXINFO*>(parameter);
		limits->ptMinTrackSize = {bounds.right - bounds.left, bounds.bottom - bounds.top};
	}

	void Place(int control, int left, int top, int width, int height, bool expand, bool right = false,
		bool stretch = false) const
	{
		RECT bounds{left, top, left + width, top + height};
		MapDialogRect(dialog_, &bounds);
		SetWindowPos(GetDlgItem(dialog_, control), nullptr, bounds.left + (right ? extraWidth_ : 0),
			bounds.top + (expand ? 0 : extraHeight_), bounds.right - bounds.left + (stretch ? extraWidth_ : 0),
			bounds.bottom - bounds.top + (expand ? extraHeight_ : 0), SWP_NOACTIVATE | SWP_NOZORDER);
	}
};

} }
#endif

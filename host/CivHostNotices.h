#pragma once

#include <string>
#include <vector>

struct CivNotice
{
	std::string summary;
	std::string message;
	// Set only for a pop-up that sends the player back to the main menu: the text that the game's own text pop-up shows
	// when Bazaar's pop-up did not load.
	std::string fallback;
};

// Notices wait here until a game is running to show them.
void CivQueueNotice(const std::string& summary, const std::string& message);
void CivQueueReturnPopup(const std::string& message, const std::string& fallback);
// At the main menu, where the game such a pop-up was for is over.
void CivDropReturnPopups();
void CivReplaceNotices(const std::string& summary, const std::vector<std::string>& messages);
// Changes nothing, and returns false, when the messages are the ones last given for this summary, in any order, so a
// problem that lasts is named once.
bool CivReplaceNoticesOnce(const std::string& summary, const std::vector<std::string>& messages);
void CivForgetNamedNotices();
bool CivNoticesWaiting();
std::vector<CivNotice> CivTakeNotices();

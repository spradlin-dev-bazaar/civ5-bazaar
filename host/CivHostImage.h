#pragma once

#include "CivPluginApi.h"

#include <windows.h>

#include <string>

enum CivExportRead
{
	CIV_EXPORT_FOUND,
	CIV_EXPORT_MISSING,
	CIV_EXPORT_64_BIT,
	CIV_EXPORT_NOT_OPENED,
	// A text export longer than CIV_IMAGE_TEXT_LIMIT bytes, or with no end.
	CIV_EXPORT_TOO_LONG,
};

#define CIV_IMAGE_TEXT_LIMIT 65535

// builtRelease and the description are read only when the version is found. openError is Windows' error when the file
// could not be opened.
struct CivPluginImage
{
	CivExportRead versionRead;
	DWORD openError;
	CivApiVersion built;
	int builtRelease;
	CivExportRead descriptionRead;
	std::string description;
};

CivPluginImage CivImageReadPlugin(const std::string& path);
bool CivImageThreadInside(HMODULE module);

/*
 * LegacyClonk
 *
 * Copyright (c) 1998-2000, Matthes Bender (RedWolf Design)
 * Copyright (c) 2017-2026, The LegacyClonk Team and contributors
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 *
 * "Clonk" is a registered trademark of Matthes Bender, used with permission.
 * See accompanying file "TRADEMARK" for details.
 *
 * To redistribute this file separately, substitute the full license texts
 * for the above references.
 */

/* Linux conversion by Günther Brammer, 2005 */

/* Lots of file helpers */

#include <Standard.h>
#include <StdFile.h>
#include <StdBuf.h>

#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <stdlib.h>
#include <ctype.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>

/* Path & Filename */

// Return pointer to position after last backslash.

char *GetFilename(char *szPath)
{
	if (!szPath) return nullptr;
	char *pPos, *pFilename = szPath;
	for (pPos = szPath; *pPos; pPos++) if (*pPos == DirectorySeparator || *pPos == '/') pFilename = pPos + 1;
	return pFilename;
}

const char *GetFilename(const char *szPath)
{
	return GetFilename(const_cast<char *>(szPath));
}

const char *GetFilenameOnly(const char *strFilename)
{
	// Get filename to static buffer
	static char strBuffer[_MAX_PATH + 1];
	SCopy(GetFilename(strFilename), strBuffer);
	// Truncate extension
	RemoveExtension(strBuffer);
	// Return buffer
	return strBuffer;
}

const char *GetC4Filename(const char *szPath)
{
	// returns path to file starting at first .c4*-directory.
	if (!szPath) return nullptr;
	const char *pPos, *pFilename = szPath;
	for (pPos = szPath; *pPos; pPos++)
	{
		if (*pPos == DirectorySeparator || *pPos == '/')
		{
			if (pPos >= szPath + 4 && SEqual2NoCase(pPos - 4, ".c4")) return pFilename;
			pFilename = pPos + 1;
		}
	}
	return pFilename;
}

int GetTrailingNumber(const char *strString)
{
	// Default
	int iNumber = 0;
	// Start from end
	const char *cpPos = strString + SLen(strString);
	// Walk back while number
	while ((cpPos > strString) && Inside(*(cpPos - 1), '0', '9')) cpPos--;
	// Scan number
	sscanf(cpPos, "%d", &iNumber);
	// Return result
	return iNumber;
}

// Return pointer to last file extension.

char *GetExtension(char *szFilename)
{
	int pos, end;
	for (end = 0; szFilename[end]; end++);
	pos = end;
	while ((pos > 0) && (szFilename[pos - 1] != '.') && (szFilename[pos - 1] != DirectorySeparator)) --pos;
	if ((pos > 0) && szFilename[pos - 1] == '.') return szFilename + pos;
	return szFilename + end;
}

const char *GetExtension(const char *szFilename)
{
	return GetExtension(const_cast<char *>(szFilename));
}

void RealPath(const char *szFilename, char *pFullFilename)
{
	char *pSuffix = nullptr;
	char szCopy[_MAX_PATH + 1];
	for (;;)
	{
		// Try to convert to full filename. Note this might fail if the given file doesn't exist
		if (realpath(szFilename, pFullFilename))
			break;
		// ... which is undesired behaviour here. Try to reduce the filename until it works.
		if (!pSuffix)
		{
			SCopy(szFilename, szCopy, _MAX_PATH);
			szFilename = szCopy;
			pSuffix = szCopy + SLen(szCopy);
		}
		else
			*pSuffix = '/';
		while (pSuffix > szCopy)
			if (*--pSuffix == '/')
				break;
		if (pSuffix <= szCopy)
		{
			// Give up: Just copy whatever we got
			SCopy(szFilename, pFullFilename, _MAX_PATH);
			return;
		}
		*pSuffix = 0;
	}
	// Append suffix
	if (pSuffix)
	{
		*pSuffix = '/';
		SAppend(pSuffix, pFullFilename, _MAX_PATH);
	}
}

// Copy (extended) parent path (without backslash) to target buffer.

bool GetParentPath(const char *szFilename, char *szBuffer)
{
	// Prepare filename
	SCopy(szFilename, szBuffer, _MAX_PATH);
	// Extend relative single filenames
	if (!SCharCount(DirectorySeparator, szFilename)) RealPath(szFilename, szBuffer);
	// Truncate path
	return TruncatePath(szBuffer);
}

bool GetParentPath(const char *szFilename, StdStrBuf *outBuf)
{
	char buf[_MAX_PATH + 1]; *buf = '\0';
	if (!GetParentPath(szFilename, buf)) return false;
	outBuf->Copy(buf);
	return true;
}

bool GetRelativePath(const char *strPath, const char *strRelativeTo, char *strBuffer, int iBufferSize)
{
	// Specified path is relative to base path
	// Copy relative section
	const char *szCpy;
	SCopy(szCpy = GetRelativePathS(strPath, strRelativeTo), strBuffer, iBufferSize);
	// return whether it was made relative
	return szCpy != strPath;
}

const char *GetRelativePathS(const char *strPath, const char *strRelativeTo)
{
	// Specified path is relative to base path
	if (SEqual2(strPath, strRelativeTo))
	{
		// return relative section
		return strPath + SLen(strRelativeTo) + ((strPath[SLen(strRelativeTo)] == DirectorySeparator) ? +1 : 0);
	}
	// Not relative: return full path
	return strPath;
}

bool IsGlobalPath(const char *szPath)
{
	// /usr/bin, \Temp\, ...
	if (*szPath == DirectorySeparator) return true;
	return false;
}

// Truncate string before last backslash.

bool TruncatePath(char *szPath)
{
	if (!szPath) return false;
	int iBSPos;
	iBSPos = SCharLastPos(DirectorySeparator, szPath);
	int iBSPos2;
	iBSPos2 = SCharLastPos('\\', szPath);
	if (iBSPos2 > iBSPos) fprintf(stderr, "Warning: TruncatePath with a \\ (%s)\n", szPath);
	if (iBSPos < 0) return false;
	szPath[iBSPos] = 0;
	return true;
}

// Append terminating backslash if not present.

void AppendBackslash(char *szFilename)
{
	const auto i = SLen(szFilename);
	if (i > 0) if (szFilename[i - 1] == DirectorySeparator) return;
	SAppendChar(DirectorySeparator, szFilename);
}

// Remove terminating backslash if present.

void TruncateBackslash(char *szFilename)
{
	const auto i = SLen(szFilename);
	if (i > 0) if (szFilename[i - 1] == DirectorySeparator) szFilename[i - 1] = 0;
}

// Append extension if no extension.

void DefaultExtension(char *szFilename, const char *szExtension)
{
	if (!(*GetExtension(szFilename)))
	{
		SAppend(".", szFilename); SAppend(szExtension, szFilename);
	}
}

// Append or overwrite extension.

void EnforceExtension(char *szFilename, const char *szExtension)
{
	char *ext = GetExtension(szFilename);
	if (ext[0]) { SCopy(szExtension, ext); }
	else { SAppend(".", szFilename); SAppend(szExtension, szFilename); }
}

void EnforceExtension(StdStrBuf *sFilename, const char *szExtension)
{
	assert(sFilename);
	const char *ext = GetExtension(sFilename->getData());
	if (ext[0]) { sFilename->ReplaceEnd(ext - sFilename->getData(), szExtension); }
	else { sFilename->AppendChar('.'); sFilename->Append(szExtension); }
}

// remove extension

void RemoveExtension(char *szFilename)
{
	char *ext = GetExtension(szFilename);
	if (ext[0]) ext[-1] = 0;
}

void RemoveExtension(StdStrBuf *psFileName)
{
	if (psFileName && *psFileName)
	{
		RemoveExtension(psFileName->getMData());
		psFileName->SetLength(strlen(psFileName->getData()));
	}
}

// Enforce indexed extension until item does not exist.

void MakeTempFilename(char *szFilename)
{
	DefaultExtension(szFilename, "tmp");
	char *fn_ext = GetExtension(szFilename);
	int cnum = -1;
	do
	{
		cnum++;
		FormatWithNull(std::span<char, 4>{fn_ext, 4}, "{:03}", cnum);
	} while (FileExists(szFilename) && (cnum < 999));
}

void MakeTempFilename(StdStrBuf *sFilename)
{
	assert(sFilename);
	if (!sFilename->getLength()) sFilename->Copy("temp.tmp");
	EnforceExtension(sFilename, "tmp");
	char *fn_ext = GetExtension(sFilename->getMData());
	int cnum = -1;
	do
	{
		cnum++;
		FormatWithNull(std::span<char, 4>{fn_ext, 4}, "{:03}", cnum);
	} while (FileExists(sFilename->getData()) && (cnum < 999));
}

bool WildcardListMatch(const char *szWildcardList, const char *szString)
{
	// safety
	if (!szString || !szWildcardList) return false;
	// match any item in list
	StdStrBuf sWildcard, sWildcardList(szWildcardList, false);
	int32_t i = 0;
	while (sWildcardList.GetSection(i++, &sWildcard, '|'))
	{
		if (WildcardMatch(sWildcard.getData(), szString)) return true;
	}
	// none matched
	return false;
}

bool WildcardMatch(const char *szWildcard, const char *szString)
{
	// safety
	if (!szString || !szWildcard) return false;
	// match char-wise
	const char *pWild = szWildcard, *pPos = szString;
	const char *pLWild = nullptr, *pLPos = nullptr; // backtracking
	while (*pWild || pLWild)
		// string wildcard?
		if (*pWild == '*')
		{
			pLWild = ++pWild; pLPos = pPos;
		}
		// nothing left to match?
		else if (!*pPos)
			break;
		// equal or one-character-wildcard? proceed
		else if (*pWild == '?' || C4Strings::ToLower(*pWild) == C4Strings::ToLower(*pPos))
		{
			pWild++; pPos++;
		}
		// backtrack possible?
		else if (pLPos)
		{
			pWild = pLWild; pPos = ++pLPos;
		}
		// match failed
		else
			return false;
	// match complete if both strings are fully matched
	return !*pWild && !*pPos;
}

// !"§%&/=?+*#:;<>\.
#define SStripChars "!\"\xa7%&/=?+*#:;<>\\."
// create a valid file name from some title
void MakeFilenameFromTitle(char *szTitle)
{
	// copy all chars but those to be stripped
	char *szFilename = szTitle, *szTitle2 = szTitle;
	while (*szTitle2)
	{
		bool fStrip;
		if (IsWhiteSpace(*szTitle2))
			fStrip = (szFilename == szTitle);
		else
			fStrip = (SCharPos(*szTitle2, SStripChars) >= 0);
		if (!fStrip) *szFilename++ = *szTitle2;
		++szTitle2;
	}
	// truncate spaces from end
	while (IsWhiteSpace(*--szFilename)) if (szFilename == szTitle) { --szFilename; break; }
	// terminate
	*++szFilename = 0;
	// no name? (only invalid chars)
	if (!*szTitle) SCopy("unnamed", szTitle, 50);
	// done
}

/* Files */

bool FileExists(const char *szFilename)
{
	return (!access(szFilename, F_OK));
}

size_t FileSize(const char *szFilename)
{
	struct stat stStats;
	if (stat(szFilename, &stStats)) return 0;
	return stStats.st_size;
}

// operates on a filedescriptor from open or fileno
size_t FileSize(int fdes)
{
	struct stat stStats;
	if (fstat(fdes, &stStats)) return 0;
	return stStats.st_size;
}

time_t FileTime(const char *szFilename)
{
	struct stat stStats;
	if (stat(szFilename, &stStats) != 0) return 0;
	return static_cast<int>(stStats.st_mtime);
}

bool EraseFile(const char *szFilename)
{
	// either unlink or remove could be used. Well, stick to ANSI C where possible.
	if (remove(szFilename))
	{
		if (errno == ENOENT)
		{
			// Hah, here the wrapper actually makes sense:
			// The engine only cares about the file not being there after this call.
			return true;
		}
		return false;
	}
	return true;
}

bool CopyFileTo(const char *szSource, const char *szTarget, bool FailIfExists)
{
	int fds = open(szSource, O_RDONLY);
	if (!fds) return false;
	struct stat info; fstat(fds, &info);
	int fdt = open(szTarget, O_WRONLY | O_CREAT | (FailIfExists ? O_EXCL : O_TRUNC), info.st_mode);
	if (!fdt)
	{
		close(fds);
		return false;
	}
	char buffer[1024]; ssize_t l;
	while ((l = read(fds, buffer, sizeof(buffer))) > 0) write(fdt, buffer, l);
	close(fds);
	close(fdt);
	// On error, return false
	return l != -1;
}

bool RenameFile(const char *szFilename, const char *szNewFilename)
{
	if (rename(szFilename, szNewFilename) < 0)
	{
		if (CopyFileTo(szFilename, szNewFilename, false))
		{
			return EraseFile(szFilename);
		}
		return false;
	}
	return true;
}

bool MakeOriginalFilename(char *szFilename)
{
	// safety
	if (!szFilename) return false;
	if (SCharPos('*', szFilename) != -1)
	{
		fputs("Warning: MakeOriginalFilename with \"", stderr);
		fputs(szFilename, stderr);
		fputs("\"!\n", stderr);
	}
	return true;
}

/* Directories */

const char *GetWorkingDirectory()
{
	static char buf[_MAX_PATH + 1];
	return getcwd(buf, _MAX_PATH);
}

bool SetWorkingDirectory(const char *path)
{
	return (chdir(path) == 0);
}

// MakeDirectory: true on success
bool MakeDirectory(const char *pathname, void *)
{
	// mkdir: false on success
	return !mkdir(pathname, S_IREAD | S_IWRITE | S_IEXEC);
}

bool DirectoryExists(const char *szFilename)
{
	// Ignore trailing slash or backslash
	char bufFilename[_MAX_PATH + 1];
	if (szFilename && szFilename[0])
		if ((szFilename[SLen(szFilename) - 1] == '\\') || (szFilename[SLen(szFilename) - 1] == '/'))
		{
			SCopy(szFilename, bufFilename, _MAX_PATH);
			bufFilename[SLen(bufFilename) - 1] = 0;
			szFilename = bufFilename;
		}
	// Check file attributes
	struct stat stStats;
	if (stat(szFilename, &stStats) != 0) return 0;
	return (S_ISDIR(stStats.st_mode));
	return false;
}

bool CopyDirectory(const char *szSource, const char *szTarget, bool fResetAttributes)
{
	// Source check
	if (!szSource || !szTarget) return false;
	if (!DirectoryExists(szSource)) return false;
	// Do not process system navigation directories
	if (SEqual(GetFilename(szSource), ".")
		|| SEqual(GetFilename(szSource), ".."))
		return true;
	// Overwrite target
	if (!EraseItem(szTarget)) return false;
	// Create target directory
	bool status = true;
	if (mkdir(szTarget, 0777) != 0) return false;
	DIR *d = opendir(szSource);
	dirent *ent;
	char itemsource[_MAX_PATH + 1], itemtarget[_MAX_PATH + 1];
	while ((ent = readdir(d)))
	{
		SCopy(szSource, itemsource); AppendBackslash(itemsource); SAppend(ent->d_name, itemsource);
		SCopy(szTarget, itemtarget); AppendBackslash(itemtarget); SAppend(ent->d_name, itemtarget);
		if (!CopyItem(itemsource, itemtarget, fResetAttributes)) status = false;
	}
	closedir(d);
	return status;
}

bool EraseDirectory(const char *szDirName)
{
	// Do not process system navigation directories
	if (SEqual(GetFilename(szDirName), ".")
		|| SEqual(GetFilename(szDirName), ".."))
		return true;
	char path[_MAX_PATH + 1];
	DIR *d = opendir(szDirName);
	dirent *ent;
	while ((ent = readdir(d)))
	{
		SCopy(szDirName, path); AppendBackslash(path); SAppend(ent->d_name, path);
		if (!EraseItem(path)) return false;
	}
	closedir(d);
	// Check working directory
	if (SEqual(szDirName, GetWorkingDirectory()))
	{
		// Will work only if szDirName is full path and correct case!
		SCopy(GetWorkingDirectory(), path);
		int lbacks = SCharLastPos(DirectorySeparator, path);
		if (lbacks > -1)
		{
			path[lbacks] = 0; SetWorkingDirectory(path);
		}
	}
	// Remove directory
	return (rmdir(szDirName) == 0 || errno == ENOENT);
}

/* Items */

bool RenameItem(const char *szItemName, const char *szNewItemName)
{
	// FIXME: What if the directory would have to be copied?
	return RenameFile(szItemName, szNewItemName);
}

bool EraseItem(const char *szItemName)
{
	if (!EraseFile(szItemName)) return EraseDirectory(szItemName);
	else return true;
}

bool CreateItem(const char *szItemname)
{
	// Overwrite any old item
	EraseItem(szItemname);
	// Create dummy item
	FILE *fhnd;
	if (!(fhnd = fopen(szItemname, "wb"))) return false;
	fclose(fhnd);
	// Success
	return true;
}

bool CopyItem(const char *szSource, const char *szTarget, bool fResetAttributes)
{
	// Check for identical source and target
	if (ItemIdentical(szSource, szTarget)) return true;
	// Copy directory
	if (DirectoryExists(szSource))
		return CopyDirectory(szSource, szTarget, fResetAttributes);
	// Copy file
	if (!CopyFileTo(szSource, szTarget, false)) return false;
	// Reset any attributes if desired
	if (fResetAttributes) if (chmod(szTarget, S_IRWXU)) return false;
	return true;
}

bool MoveItem(const char *szSource, const char *szTarget)
{
	if (ItemIdentical(szSource, szTarget)) return true;
	return RenameFile(szSource, szTarget);
}

bool ItemIdentical(const char *szFilename1, const char *szFilename2)
{
	char szFullFile1[_MAX_PATH + 1], szFullFile2[_MAX_PATH + 1];
	RealPath(szFilename1, szFullFile1); RealPath(szFilename2, szFullFile2);
	if (SEqual(szFullFile1, szFullFile2)) return true;
	return false;
}

// Multi File Processing

DirectoryIterator::DirectoryIterator() : d{} { filename[0] = 0; }

void DirectoryIterator::Reset()
{
	if (d)
	{
		closedir(d);
		d = nullptr;
	}
	filename[0] = 0;
}

void DirectoryIterator::Reset(const char *dirname)
{
	if (d)
	{
		closedir(d);
	}
	if (!dirname[0]) dirname = ".";
	SCopy(dirname, filename);
	AppendBackslash(filename);
	d = opendir(dirname);
	this->operator++();
}

DirectoryIterator::DirectoryIterator(const char *dirname)
{
	if (!dirname[0]) dirname = ".";
	SCopy(dirname, filename);
	AppendBackslash(filename);
	d = opendir(dirname);
	this->operator++();
}

DirectoryIterator &DirectoryIterator::operator++()
{
	if (d && (ent = readdir(d)))
	{
		if (ent->d_name[0] == '.' && (ent->d_name[1] == '.' || ent->d_name[1] == 0))
			return operator++();
		SCopy(ent->d_name, GetFilename(filename));
	}
	else
	{
		filename[0] = 0;
	}
	return *this;
}

DirectoryIterator::~DirectoryIterator()
{
	if (d) closedir(d);
}

const char *DirectoryIterator::operator*() const { return filename[0] ? filename : nullptr; }
void DirectoryIterator::operator++(int) { operator++(); }

int ForEachFile(const char *szDirName, bool(*fnCallback)(const char *))
{
	if (!szDirName || !fnCallback)
		return 0;
	char szFilename[_MAX_PATH + 1];
	SCopy(szDirName, szFilename);
	bool fHasWildcard = (SCharPos('*', szFilename) >= 0);
	if (!fHasWildcard) // parameter without wildcard: Append "/*.*" or "\*.*"
		AppendBackslash(szFilename);
	int iFileCount = 0;
	if (fHasWildcard) fprintf(stderr, "Warning: ForEachFile with * (%s)\n", szDirName);
	DIR *d = opendir(szDirName);
	dirent *ent;
	while ((ent = readdir(d)))
	{
		SCopy(ent->d_name, GetFilename(szFilename));
		if ((*fnCallback)(szFilename))
			iFileCount++;
	}
	closedir(d);
	return iFileCount;
}

// Text Files

bool ReadFileLine(FILE *fhnd, char *tobuf, int maxlen)
{
	int cread;
	int inc;
	if (!fhnd || !tobuf) return 0;
	for (cread = 0; cread < maxlen; cread++)
	{
		inc = fgetc(fhnd);
		if (inc == 0x0D) // Binary text file line feed
		{
			fgetc(fhnd); break;
		}
		if (inc == 0x0A) break; // Text file line feed
		if (!inc || (inc == EOF)) break; // End of file
		*tobuf = static_cast<char>(inc); tobuf++;
	}
	*tobuf = 0;
	if (inc == EOF) return 0;
	return 1;
}

void AdvanceFileLine(FILE *fhnd)
{
	int cread, loops = 0;
	if (!fhnd) return;
	do
	{
		cread = fgetc(fhnd);
		if (cread == EOF) { rewind(fhnd); loops++; }
	} while ((cread != 0x0A) && (loops < 2));
}

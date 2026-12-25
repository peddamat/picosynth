// Which files on the card may be the one that a project misses.
#pragma once

namespace monad {

// How much the name of a file looks like the wanted one, 0 for not at all. Both are paths below the sample folder.
// Folders, the extension, case, separators and the order of words do not count. Numbers only decide between names,
// unless the wanted name is nothing but numbers. The type of the file is not looked at.
int NameSimilarity(const char* wanted, const char* candidate);

}  // namespace monad

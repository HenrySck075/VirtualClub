#pragma once

class YamlSettings;

/// Performs various compatibility migrations for at least 5 previous versions.
bool performCompatMigration();


// Individual functions called in the function above

bool performModsOrderValueUpdating(YamlSettings& store);

# Spaceship Crew Manager

A standalone local browser interface for the existing SQLite crew database. It shares profiles, birthdays, portrait paths, role difficulty defaults and difficulty locks with the game. The game's Parent settings remain available.

## Start

On macOS, double-click **Start Profile Manager.command**. On Windows, double-click **Start Profile Manager.bat** with Python 3 installed. The tool opens a browser tab on your computer and uses the existing local crew database.

The default database is discovered from the operating system. To choose a different existing database, run:

```sh
python3 profile_manager.py --database "/path/to/Crew.sqlite3"
```

Unlock the manager with the same Parent PIN as the game. If a new database has no PIN, set one through the game's Parent settings first.

Close the game before saving changes because the game holds an in-memory copy of the database while running. The manager detects a running packaged game and blocks saves. It uses a database transaction and reloads the current data each time, preserving existing profiles, profile IDs, PIN and flight history. If a record changed since it was opened, refresh the profile before trying again.

## Manage profiles

- Drag profiles in the list to arrange them in your preferred order. The order saves automatically. The next game build will use Custom order by default.
- Add a profile, enter a name and birthday, choose a PNG or JPEG picture, and assign Easier, Standard or Harder for each role.
- Check Lock default to prevent kids from changing a role's default difficulty during crew selection.
- Click Save profile to write changes immediately to the crew database. New pictures are copied into its Profile Pictures folder.
- Archive profiles to hide them from crew selection while retaining previous playthroughs. Show archived profiles to restore them.
- Lock the manager when finished or use Close manager to exit its local server.

The server listens only on localhost. No internet connection or external account is needed. Python's standard library is the only runtime dependency.

## Test

```sh
python3 -m unittest -v
```

The tests use a temporary database and cover profile creation/editing, pictures, archive/restore, preservation of history and unknown fields, running-game protection and PIN-gated HTTP access.

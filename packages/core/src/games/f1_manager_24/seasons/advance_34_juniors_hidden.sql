-- The season's list of juniors not old enough yet (Custom_SW_Juniors, read each day by the season's own trigger).
CREATE TABLE IF NOT EXISTS main.Custom_SW_Juniors (StaffID INTEGER PRIMARY KEY, ReturnSeason INTEGER NOT NULL);
UPDATE main.Staff_GameData SET Retired = 0 WHERE StaffID IN (
  SELECT StaffID FROM main.Custom_SW_Juniors WHERE ReturnSeason <= (SELECT v FROM temp._p WHERE k = 'to')
  OR StaffID IN (SELECT StaffID FROM s.Staff_GameData WHERE Retired = 0));
DELETE FROM main.Custom_SW_Juniors WHERE ReturnSeason <= (SELECT v FROM temp._p WHERE k = 'to')
  OR StaffID IN (SELECT StaffID FROM s.Staff_GameData WHERE Retired = 0);
INSERT OR REPLACE INTO main.Custom_SW_Juniors (StaffID, ReturnSeason)
  SELECT StaffID, ReturnSeason FROM s.Custom_SW_Juniors WHERE ReturnSeason > (SELECT v FROM temp._p WHERE k = 'to')
  AND StaffID IN (SELECT StaffID FROM main.Staff_GameData WHERE Retired = 1);
-- the row that keeps the game's own numbering above the ids of the seasons' people
INSERT OR IGNORE INTO main.Staff_BasicData (StaffID, FirstName, LastName, CountryID, DOB, DOB_ISO, Gender, IsGeneratedStaff, IsGeneratedForCustomTeam)
  SELECT StaffID, FirstName, LastName, CountryID, DOB, DOB_ISO, Gender, IsGeneratedStaff, IsGeneratedForCustomTeam
  FROM s.Staff_BasicData WHERE StaffID = 29999;

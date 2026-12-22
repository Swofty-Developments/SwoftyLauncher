-- The season's list of juniors not old enough yet (Custom_SW_Juniors). Those due by now come out; temp._hidden holds
-- the ones it still keeps back.
CREATE TABLE IF NOT EXISTS main.Custom_SW_Juniors (StaffID INTEGER PRIMARY KEY, ReturnSeason INTEGER NOT NULL);
UPDATE main.Staff_GameData SET Retired = 0 WHERE StaffID IN (
  SELECT StaffID FROM main.Custom_SW_Juniors WHERE ReturnSeason <= (SELECT v FROM temp._p WHERE k = 'to')
  OR StaffID IN (SELECT StaffID FROM s.Staff_GameData WHERE Retired = 0));
DELETE FROM main.Custom_SW_Juniors WHERE ReturnSeason <= (SELECT v FROM temp._p WHERE k = 'to')
  OR StaffID IN (SELECT StaffID FROM s.Staff_GameData WHERE Retired = 0);
INSERT INTO temp._hidden SELECT StaffID FROM s.Custom_SW_Juniors WHERE ReturnSeason > (SELECT v FROM temp._p WHERE k = 'to');
-- the row that keeps the game's own numbering above the ids of the seasons' people
INSERT OR IGNORE INTO main.Staff_BasicData (StaffID, FirstName, LastName, CountryID, DOB, DOB_ISO, Gender, IsGeneratedStaff, IsGeneratedForCustomTeam)
  SELECT StaffID, FirstName, LastName, CountryID, DOB, DOB_ISO, Gender, IsGeneratedStaff, IsGeneratedForCustomTeam
  FROM s.Staff_BasicData WHERE StaffID = 29999;

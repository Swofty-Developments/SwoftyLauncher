-- The season's list of juniors not old enough yet (Custom_SW_Juniors): temp._hidden holds the ones it keeps back.
INSERT INTO temp._hidden SELECT StaffID FROM s.Custom_SW_Juniors WHERE ReturnSeason > (SELECT v FROM temp._p WHERE k = 'to');
-- never someone the player had signed, nor someone already out in a save that has had its own list: released or not,
-- they stay where the player can sign them
DROP TABLE IF EXISTS temp._had;
CREATE TEMP TABLE _had AS SELECT 1 AS listed FROM main.sqlite_master WHERE type = 'table' AND name = 'Custom_SW_Juniors';
CREATE TABLE IF NOT EXISTS main.Custom_SW_Juniors (StaffID INTEGER PRIMARY KEY, ReturnSeason INTEGER NOT NULL);
DROP TABLE IF EXISTS temp._yours;
CREATE TEMP TABLE _yours AS SELECT StaffID FROM temp._hidden WHERE StaffID IN
  (SELECT StaffID FROM main.Staff_Contracts WHERE ContractType IN (0, 3) AND TeamID = (SELECT team FROM temp._ctx))
  OR (EXISTS (SELECT 1 FROM temp._had) AND StaffID NOT IN (SELECT StaffID FROM main.Custom_SW_Juniors)
    AND StaffID IN (SELECT StaffID FROM main.Staff_GameData WHERE Retired <= 0));
DELETE FROM temp._hidden WHERE StaffID IN (SELECT StaffID FROM temp._yours);
DROP TABLE temp._had;
-- the row that keeps the game's own numbering above the ids of the seasons' people
INSERT OR IGNORE INTO main.Staff_BasicData (StaffID, FirstName, LastName, CountryID, DOB, DOB_ISO, Gender, IsGeneratedStaff, IsGeneratedForCustomTeam)
  SELECT StaffID, FirstName, LastName, CountryID, DOB, DOB_ISO, Gender, IsGeneratedStaff, IsGeneratedForCustomTeam
  FROM s.Staff_BasicData WHERE StaffID = 29999;

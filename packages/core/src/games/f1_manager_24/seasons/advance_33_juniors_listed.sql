-- The season's list of juniors not old enough yet (Custom_SW_Juniors): temp._hidden holds the ones it keeps back.
INSERT INTO temp._hidden SELECT StaffID FROM s.Custom_SW_Juniors WHERE ReturnSeason > (SELECT v FROM temp._p WHERE k = 'to');
-- never someone the player had signed: released or not, they stay where the player can sign them
DROP TABLE IF EXISTS temp._yours;
CREATE TEMP TABLE _yours AS SELECT StaffID FROM temp._hidden WHERE StaffID IN
  (SELECT StaffID FROM main.Staff_Contracts WHERE ContractType IN (0, 3) AND TeamID = (SELECT team FROM temp._ctx));
DELETE FROM temp._hidden WHERE StaffID IN (SELECT StaffID FROM temp._yours);
-- the row that keeps the game's own numbering above the ids of the seasons' people
INSERT OR IGNORE INTO main.Staff_BasicData (StaffID, FirstName, LastName, CountryID, DOB, DOB_ISO, Gender, IsGeneratedStaff, IsGeneratedForCustomTeam)
  SELECT StaffID, FirstName, LastName, CountryID, DOB, DOB_ISO, Gender, IsGeneratedStaff, IsGeneratedForCustomTeam
  FROM s.Staff_BasicData WHERE StaffID = 29999;

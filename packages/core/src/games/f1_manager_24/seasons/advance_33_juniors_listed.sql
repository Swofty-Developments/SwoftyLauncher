-- The season's list of juniors not old enough yet (Custom_SW_Juniors): temp._hidden holds the ones it keeps back.
INSERT INTO temp._hidden SELECT StaffID FROM s.Custom_SW_Juniors WHERE ReturnSeason > (SELECT v FROM temp._p WHERE k = 'to');
-- the row that keeps the game's own numbering above the ids of the seasons' people
INSERT OR IGNORE INTO main.Staff_BasicData (StaffID, FirstName, LastName, CountryID, DOB, DOB_ISO, Gender, IsGeneratedStaff, IsGeneratedForCustomTeam)
  SELECT StaffID, FirstName, LastName, CountryID, DOB, DOB_ISO, Gender, IsGeneratedStaff, IsGeneratedForCustomTeam
  FROM s.Staff_BasicData WHERE StaffID = 29999;

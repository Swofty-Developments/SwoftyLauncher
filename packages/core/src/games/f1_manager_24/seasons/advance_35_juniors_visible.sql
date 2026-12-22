-- When a junior shows up is the season's call: whoever it newly lists as active is brought out of hiding.
UPDATE main.Staff_GameData SET Retired = 0
  WHERE Retired = 1 AND StaffType = 0
  AND StaffID IN (SELECT StaffID FROM s.Staff_GameData WHERE Retired = 0)
  AND StaffID IN (SELECT StaffID FROM v.Staff_GameData WHERE Retired = 1);

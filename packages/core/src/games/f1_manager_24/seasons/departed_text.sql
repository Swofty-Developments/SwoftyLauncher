UPDATE main.Staff_BasicData SET FirstName = (SELECT text FROM temp._text WHERE key = FirstName)
  WHERE FirstName IN (SELECT key FROM temp._text);
UPDATE main.Staff_BasicData SET LastName = (SELECT text FROM temp._text WHERE key = LastName)
  WHERE LastName IN (SELECT key FROM temp._text);
UPDATE main.Staff_DriverData SET DriverCode = (SELECT text FROM temp._text WHERE key = DriverCode)
  WHERE DriverCode IN (SELECT key FROM temp._text);

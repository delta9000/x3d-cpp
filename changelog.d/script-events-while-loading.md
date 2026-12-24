### Fixed

- A Script whose program arrives from the network after the world has started
  gets the last event of each of its fields. It missed what the world sent as it
  opened, such as the first event of a ProximitySensor.

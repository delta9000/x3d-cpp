### Fixed

- DirectionalLight and SpotLight retain their direction when a scene uses
  very short or long vectors. The extracted light axis is normalized after
  applying the parent transform.

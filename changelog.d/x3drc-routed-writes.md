### Security

- X3DRC editors can no longer change a url, a DIS endpoint or a microphone through a field that
  the scene's ROUTEs lead to it, and every field of `MicrophoneSource` and `streamIdentifier`
  now need the `admin` role.
- An X3DRC `expose` rule with a root path stays with the node it named when the server started.
  Before, adding or removing a root node moved the rule to another node.

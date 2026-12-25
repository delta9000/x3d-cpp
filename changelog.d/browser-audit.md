### Security

- A web site whose name leads to a public and a local address no longer counts as a local
  server in the desktop browser. Its worlds could read from the user's machine and network.
- A Script cannot change the desktop browser's question about a web page while the user reads it. The
  buttons that agree to a question work once it has stood for half a second, and the answer
  goes only to the world that asked.
- The question about a web page shows its address without a user name, which could pass for the site.

### Fixed

- A saved copy in the desktop browser no longer has a scene panel change on another node when a Script had added
  or removed nodes beside the changed one, and a change made while the node's row was closed is in the copy.
- After `Browser.replaceWorld` the desktop browser saves a copy of the world that runs, not of the file that
  ran before, and it still loads the file again when that changes.
- Files whose addresses make one a folder of the other no longer stop a copy from being saved.
- "Always" for a folder in the desktop browser also covers the folders below it.
- An address without `https://` can have another address in its query.

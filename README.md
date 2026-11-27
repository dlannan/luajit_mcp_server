# luajit_mcp_server

A luajit based mcp server that can be used to provice mcp services to almost anything.


# References 

The system here uses the excellent mcp server C based framework here:

https://github.com/hkr04/cpp-mcp/tree/main

MCP Server testing is done using this MCP Inspector here:

https://github.com/docker/mcp-inspector

These tools have helped make building this very quick and easy.

# What is this?

The luajit_mcp_server is a bit more than your usual MCP server. The structure of the server provides the ability for anyone to build their own MCP interfaces to their own systems regardless of your app/dev/language you are using.

The luajit_mcp_server might be better described as a mcp server gateway which allows:
- Registering of APIs with the mcp server that it can discover.
- Getting information about the system information (what the server is presenting to the MCP service)
- Execution calls allowed that clients can participate in (these are defined by you).
- Access folders and rights for changes allowed within the project space defined.

and much more...

## Quick start

To build the server_luajit.dll:
- Run the build.bat file in the cpp-mcp folder
- server_luajit.dll shall be copied to ./bin folder

To run the mcp with the test entries:
- Open a terminal in the root folder.
- Run the prompt: ```.\bin\luajit.exe .\project\luajit_mcp_test.lua```
- The server will start and you can use MCP server inspectors to test the tools made available.

The majority of how the above is defined is in Luajit script. The Project folder is currently where testing and prototyping is happening. 

Over time this shall become a tool to allow the building of exentions in my own game engine by agents.

# Adaptable

The services and execution that is allowed is entirely up the to writer of the scripts and how they are exposed. 

The tool can be used for JS apps, C++ apps or any type of automation. The luajit environment allows easy and simple binding to almost anything - using the vast array libs and packages in the Lua ecosystem.

Examples for various use cases shall be included. 

# Summary

This is an early prototype and it is expected to be unstable at the current time. There will be some concerted effort to ensure the main branch is as stable as possible.

# Licensing 

MIT License. 

Copyright 2026 David Lannan

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the “Software”), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

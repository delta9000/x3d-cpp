//! Another program controls the world in the window.
#![cfg(unix)] // The library has no X3DRC server on Windows.
mod common;

use common::*;
use egui_kittest::kittest::Queryable;
use std::{
    io::{BufRead, BufReader, Read, Write},
    net::TcpStream,
};
use x3d_browser::engine::Report;

/// Just enough of a WebSocket for short messages.
struct Client(BufReader<TcpStream>);
impl Client {
    // The first line of the answer comes back too.
    fn connect(address: &str, token: &str) -> (Self, String) {
        let host = address
            .strip_prefix("ws://")
            .and_then(|a| a.strip_suffix("/x3drc"));
        let host = host.unwrap();
        let mut stream = TcpStream::connect(host).unwrap();
        write!(
            stream,
            "GET /x3drc HTTP/1.1\r\nHost: {host}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n\
             Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\
             Sec-WebSocket-Protocol: x3drc.0\r\nAuthorization: Bearer {token}\r\n\r\n"
        )
        .unwrap();
        let mut stream = BufReader::new(stream);
        let mut first = String::new();
        stream.read_line(&mut first).unwrap();
        let mut line = String::new();
        while line != "\r\n" && first.contains("101") {
            line.clear();
            stream.read_line(&mut line).unwrap();
        }
        (Self(stream), first)
    }
    fn send(&mut self, message: &str) {
        let n = message.len() as u16;
        let mut frame = vec![0x81, 0x80 | 126];
        frame.extend(n.to_be_bytes());
        frame.extend([0; 4]); // A mask that changes nothing.
        frame.extend(message.as_bytes());
        self.0.get_mut().write_all(&frame).unwrap();
    }
    /// The next message, while the window goes on.
    fn receive(&mut self, window: &mut Window) -> String {
        self.0.get_ref().set_nonblocking(true).unwrap();
        while self.0.fill_buf().is_err() {
            redraw(window);
        }
        self.0.get_ref().set_nonblocking(false).unwrap();
        let mut head = [0; 2];
        self.0.read_exact(&mut head).unwrap();
        let mut n = usize::from(head[1]);
        if n == 126 {
            self.0.read_exact(&mut head).unwrap();
            n = u16::from_be_bytes(head).into();
        }
        let mut text = vec![0; n];
        self.0.read_exact(&mut text).unwrap();
        String::from_utf8(text).unwrap()
    }
    /// The next message with `part` in it.
    fn after(&mut self, window: &mut Window, part: &str) -> String {
        loop {
            let message = self.receive(window);
            if message.contains(part) {
                return message;
            }
        }
    }
}

#[test]
fn another_program_paints_the_box() {
    let mut window = open("room.x3d");
    wait(&mut window, "the world", |r| title(r) == "Test room");
    redraw(&mut window);
    press(&mut window, "Menu");
    press(&mut window, "Remote control…");
    let allow = "Let programs on this computer see and change this world";
    press(&mut window, allow);
    wait(&mut window, "the listener", |r| r.remote.is_some());
    redraw(&mut window);
    save_picture(&mut window, "remote.png");
    let remote = |window: &Window| window.state().tab().engine.report().remote.clone();
    let here = remote(&window).unwrap();
    window.get_by_label("Copy the token");
    press(&mut window, "Close");

    let (_, refused) = Client::connect(&here.address, "a guess");
    assert!(refused.contains("401"), "{refused}");
    let (mut client, _) = Client::connect(&here.address, &here.token);
    client.send(
        r#"{"jsonrpc":"2.0","id":1,"method":"session.hello","params":{"protocol":{"min":"0.2","max":"0.2"},"client":{"name":"test","version":"1"}}}"#,
    );
    let hello = client.receive(&mut window);
    assert!(hello.contains(r#""role":"editor""#), "{hello}");
    client.send(
        r#"{"jsonrpc":"2.0","id":2,"method":"update.submit","params":{"ops":[{"op":"set","at":"Paint#emissiveColor","value":[1,1,0]}]}}"#,
    );
    let answer = client.receive(&mut window);
    assert!(answer.contains("accepted"), "{answer}");
    client.receive(&mut window);
    redraw(&mut window);
    let painted = find(&mut window, [255, 255, 0]).0;
    assert!(painted > 5000, "{painted}");
    client.send(
        r#"{"jsonrpc":"2.0","id":3,"method":"update.structure","params":{"edits":[{"edit":"insert","text":"<Transform translation='0 1.5 0'><Shape><Appearance><Material emissiveColor='1 0 1' diffuseColor='0 0 0'/></Appearance><Box size='1.2 1.2 1.2'/></Shape></Transform>"}]}}"#,
    );
    let answer = client.after(&mut window, r#""id":3"#);
    assert!(answer.contains("accepted"), "{answer}");
    let status = client.after(&mut window, r#""state":"processed""#);
    assert!(status.contains(r#""type":"Transform""#), "{status}");
    redraw(&mut window);
    let added = find(&mut window, [255, 0, 255]).0;
    assert!(added > 1000, "{added}");

    // The next world is not served, and the program is let go.
    window.state_mut().tab_mut().open(world("next.x3d"));
    let next = |r: &Report| title(r) == "Next room" && r.remote.is_none();
    wait(&mut window, "the next world", next);
    redraw(&mut window);
    assert!(window.query_by_label("Remote").is_none());
}

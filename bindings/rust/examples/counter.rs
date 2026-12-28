fn main() -> brow::Result<()> {
    let mut app = brow::App::from_json(include_str!("../../../examples/projects/counter.brow.json"))?;
    let options: Vec<String> = std::env::args().skip(1).collect();
    let args: Vec<&str> = options.iter().map(String::as_str).collect();
    std::process::exit(app.run(&args)?);
}

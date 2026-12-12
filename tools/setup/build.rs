// Compiles play.rc into the program: Windows shows a program file with its first icon resource.
fn main() {
    println!("cargo:rerun-if-changed=play.rc");
    println!("cargo:rerun-if-changed=../../nextclient/launcher/src/next_launcher/assets/app_icon.ico");

    if std::env::var_os("CARGO_CFG_WINDOWS").is_some() {
        embed_resource::compile("play.rc", embed_resource::NONE)
            .manifest_required()
            .expect("the icon resource did not compile");
    }
}

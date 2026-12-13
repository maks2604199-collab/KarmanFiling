plugins { kotlin("jvm"); application }

application { mainClass.set("Server") }
kotlin { jvmToolchain(17) }

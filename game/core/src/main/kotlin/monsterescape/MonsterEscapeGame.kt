package monsterescape

import com.badlogic.gdx.Game
import com.badlogic.gdx.Gdx
import com.badlogic.gdx.Screen
import com.badlogic.gdx.graphics.*
import com.badlogic.gdx.graphics.g2d.BitmapFont
import com.badlogic.gdx.graphics.g2d.TextureRegion
import com.badlogic.gdx.graphics.g3d.*
import com.badlogic.gdx.graphics.g3d.attributes.ColorAttribute
import com.badlogic.gdx.graphics.g3d.environment.DirectionalLight
import com.badlogic.gdx.graphics.g3d.utils.ModelBuilder
import com.badlogic.gdx.graphics.VertexAttributes
import com.badlogic.gdx.math.Vector3
import com.badlogic.gdx.scenes.scene2d.InputEvent
import com.badlogic.gdx.scenes.scene2d.Stage
import com.badlogic.gdx.scenes.scene2d.ui.*
import com.badlogic.gdx.scenes.scene2d.utils.ClickListener
import com.badlogic.gdx.scenes.scene2d.utils.TextureRegionDrawable
import com.badlogic.gdx.utils.ScreenUtils
import com.badlogic.gdx.utils.viewport.ScreenViewport
import com.badlogic.gdx.Input
import com.badlogic.gdx.InputAdapter
import com.badlogic.gdx.InputMultiplexer
import kotlin.math.*

class MonsterEscapeGame : Game() {
    override fun create() { setScreen(LobbyScreen(this)) }
    fun enterGame(client: NetworkClient, driver: Boolean, myId: Int, code: String) {
        Gdx.app.postRunnable { setScreen(GameScreen(this, client, driver, myId, code)) }
    }
}

private object UiAssets {
    val font by lazy { BitmapFont() }
    val skin by lazy {
        val skin = Skin()
        skin.add("default-font", font)
        fun drawable(color: Color): TextureRegionDrawable {
            val pix = Pixmap(2, 2, Pixmap.Format.RGBA8888); pix.setColor(color); pix.fill()
            val texture = Texture(pix); pix.dispose()
            return TextureRegionDrawable(TextureRegion(texture))
        }
        val white = drawable(Color.WHITE)
        skin.add("default", TextButton.TextButtonStyle().apply {
            up = drawable(Color(0.10f, 0.20f, 0.30f, 1f)); down = drawable(Color(0.18f, 0.35f, 0.48f, 1f));
            checked = down; font = UiAssets.font; fontColor = Color.WHITE
        })
        skin.add("default", TextField.TextFieldStyle().apply {
            font = UiAssets.font; fontColor = Color.WHITE; cursor = white; selection = drawable(Color(0.2f, 0.45f, 0.7f, 0.7f));
            background = drawable(Color(0.06f, 0.09f, 0.13f, 1f))
        })
        skin.add("default", Label.LabelStyle(font, Color.WHITE))
        skin
    }
}

class LobbyScreen(private val game: MonsterEscapeGame) : Screen {
    private val stage = Stage(ScreenViewport())
    private val host = TextField("127.0.0.1", UiAssets.skin)
    private val port = TextField("5000", UiAssets.skin)
    private val code = TextField("", UiAssets.skin)
    private val status = Label("Создай комнату или введи код", UiAssets.skin)
    private val players = Label("Игроков: 0 / 5", UiAssets.skin)
    private var client: NetworkClient? = null
    private var roomCode = ""
    private var isDriver = false
    private var myId = -1
    private var started = false

    init {
        val root = Table(); root.setFillParent(true); root.pad(24f)
        root.defaults().pad(7f).width(340f).height(48f)
        root.add(Label("MONSTER ESCAPE", UiAssets.skin)).height(65f).row()
        root.add(Label("Кооперативный побег · 2–5 игроков", UiAssets.skin)).row()
        root.add(Label("Адрес сервера", UiAssets.skin)).row(); root.add(host).row()
        root.add(Label("Порт", UiAssets.skin)).row(); root.add(port).row()
        root.add(Label("Код комнаты", UiAssets.skin)).row(); root.add(code).row()
        val create = TextButton("СОЗДАТЬ КОМНАТУ", UiAssets.skin)
        val join = TextButton("ПРИСОЕДИНИТЬСЯ", UiAssets.skin)
        root.add(create).row(); root.add(join).row()
        root.add(players).row(); root.add(status).height(60f).row()
        val start = TextButton("НАЧАТЬ ИГРУ", UiAssets.skin)
        root.add(start).row()
        create.addListener(object : ClickListener() { override fun clicked(event: InputEvent?, x: Float, y: Float) { connect(true) } })
        join.addListener(object : ClickListener() { override fun clicked(event: InputEvent?, x: Float, y: Float) { connect(false) } })
        start.addListener(object : ClickListener() { override fun clicked(event: InputEvent?, x: Float, y: Float) {
            val count = players.text.toString().substringAfter("Игроков: ").substringBefore(" /").toIntOrNull() ?: 0
            if (isDriver && count < 2) status.setText("Нужно минимум 2 игрока") else client?.send("START")
        } })
        stage.addActor(root)
        Gdx.input.inputProcessor = stage
    }

    private fun connect(create: Boolean) {
        if (client?.connected == true) { status.setText("Уже подключено"); return }
        val p = port.text.toIntOrNull()?.takeIf { it in 1..65535 }
        if (host.text.isBlank() || p == null) { status.setText("Проверь адрес и порт"); return }
        status.setText("Подключение...")
        val command = if (create) "CREATE" else "JOIN ${code.text.trim()}"
        val net = NetworkClient(host.text.trim(), p, { line ->
            Gdx.app.postRunnable { handleLine(line) }
        }, onDisconnected = { reason -> Gdx.app.postRunnable { if (!started) status.setText("Нет соединения: $reason") } })
        client = net
        net.connect(command)
    }

    private fun handleLine(line: String) {
        when {
            line.startsWith("ROOM ") -> { roomCode = line.substringAfter(' '); code.text = roomCode; status.setText("Комната создана: $roomCode") }
            line.startsWith("YOU ") -> { val p = line.split(' '); myId = p.getOrNull(1)?.toIntOrNull() ?: -1; isDriver = p.getOrNull(2) == "DRIVER" }
            line.startsWith("PLAYERS ") -> players.setText("Игроков: ${line.substringAfter(' ')} / 5")
            line == "OK" -> status.setText("Подключено к комнате ${code.text}")
            line == "STARTED" -> {
                started = true
                val net = client ?: return
                net.setListener { incoming ->
                    GameState.parse(incoming)?.let { parsed -> Gdx.app.postRunnable { (game.screen as? GameScreen)?.updateState(parsed) } }
                    if (incoming.startsWith("GAMEOVER")) Gdx.app.postRunnable { (game.screen as? GameScreen)?.setGameOver(incoming.endsWith("WIN")) }
                }
                game.enterGame(net, isDriver, myId, roomCode.ifBlank { code.text })
            }
            line.startsWith("ERROR ") -> status.setText("Ошибка: ${line.substringAfter(' ')}")
        }
    }

    override fun render(delta: Float) { ScreenUtils.clear(0.025f, 0.045f, 0.075f, 1f); stage.act(delta); stage.draw() }
    override fun resize(width: Int, height: Int) = stage.viewport.update(width, height, true)
    override fun pause() {}
    override fun resume() {}
    override fun hide() {}
    override fun show() { Gdx.input.inputProcessor = stage }
    override fun dispose() { if (!started) client?.close(); stage.dispose() }
}

class GameScreen(
    private val game: MonsterEscapeGame,
    private val network: NetworkClient,
    private val driver: Boolean,
    private val myId: Int,
    private val roomCode: String
) : Screen {
    private val batch = ModelBatch()
    private val camera = PerspectiveCamera(72f, Gdx.graphics.width.toFloat(), Gdx.graphics.height.toFloat())
    private val environment = Environment()
    private val models = mutableListOf<Model>()
    private val carModel: Model
    private val monsterModel: Model
    private val bigModel: Model
    private val roadModel: Model
    private val stripeModel: Model
    private val hoodModel: Model
    private val stage = Stage(ScreenViewport())
    private val hud = Label("", UiAssets.skin)
    private val status = Label(if (driver) "ВОДИТЕЛЬ" else "СТРЕЛОК", UiAssets.skin)
    @Volatile private var state = GameState()
    private var lookYaw = 0f
    private var lookPitch = 0f
    private var previousX = 0f
    private var previousY = 0f
    private var gas = false
    private var disposed = false

    init {
        camera.near = 0.1f; camera.far = 500f
        environment.set(ColorAttribute(ColorAttribute.AmbientLight, 0.72f, 0.72f, 0.78f, 1f))
        environment.add(DirectionalLight().set(Color(0.95f, 0.92f, 0.82f, 1f), Vector3(-0.5f, -1f, -0.3f)))
        val mb = ModelBuilder()
        fun box(w: Float, h: Float, d: Float, color: Color): Model = mb.createBox(w, h, d,
            Material(ColorAttribute.createDiffuse(color)), (VertexAttributes.Usage.Position or VertexAttributes.Usage.Normal).toLong()).also { models.add(it) }
        carModel = box(2.0f, 1.15f, 4.0f, Color(0.08f, 0.18f, 0.28f, 1f))
        monsterModel = box(0.9f, 1.5f, 0.8f, Color(0.62f, 0.12f, 0.10f, 1f))
        bigModel = box(4.5f, 5.2f, 3.2f, Color(0.18f, 0.20f, 0.22f, 1f))
        roadModel = box(13f, 0.25f, 40f, Color(0.12f, 0.13f, 0.15f, 1f))
        stripeModel = box(0.18f, 0.03f, 3f, Color(0.85f, 0.78f, 0.42f, 1f))
        hoodModel = box(1.7f, 0.28f, 1.6f, Color(0.06f, 0.12f, 0.18f, 1f))
        val top = Table(); top.top().left().setFillParent(true); top.pad(12f)
        top.add(status).left().row(); top.add(hud).left().padTop(6f)
        stage.addActor(top)
        val controls = Table(); controls.bottom().left().setFillParent(true); controls.pad(12f)
        if (driver) {
            val left = button("◀ РУЛЬ") { network.send("TURN LEFT") }
            val right = button("РУЛЬ ▶") { network.send("TURN RIGHT") }
            val go = button("ГАЗ") { gas = true; network.send("GAS") }
            val stop = button("ТОРМОЗ") { gas = false; network.send("STOP") }
            val grenade = button("ГРАНАТА") { network.send("GRENADE") }
            val mine = button("МИНА") { network.send("MINE") }
            controls.add(left).width(110f).height(54f).pad(3f); controls.add(right).width(110f).height(54f).pad(3f)
            controls.add(go).width(100f).height(54f).pad(3f); controls.add(stop).width(110f).height(54f).pad(3f)
            controls.add(grenade).width(105f).height(54f).pad(3f); controls.add(mine).width(90f).height(54f).pad(3f)
        } else {
            controls.add(button("СТРЕЛЯТЬ") { network.send("SHOOT") }).width(150f).height(62f).pad(6f)
        }
        stage.addActor(controls)
        val lookInput = object : InputAdapter() {
            override fun touchDown(screenX: Int, screenY: Int, pointer: Int, button: Int): Boolean { previousX = screenX.toFloat(); previousY = screenY.toFloat(); return false }
            override fun touchDragged(screenX: Int, screenY: Int, pointer: Int): Boolean {
                val dx = screenX - previousX; val dy = screenY - previousY; previousX = screenX.toFloat(); previousY = screenY.toFloat()
                if (screenX > Gdx.graphics.width * 0.28f && screenY < Gdx.graphics.height * 0.78f) {
                    lookYaw = (lookYaw - dx * 0.22f).coerceIn(if (driver) -180f else -135f, if (driver) 180f else 135f)
                    lookPitch = (lookPitch + dy * 0.12f).coerceIn(-35f, 35f)
                }
                return false
            }
            override fun mouseMoved(screenX: Int, screenY: Int): Boolean { return false }
            override fun scrolled(amountX: Float, amountY: Float): Boolean { return false }
            override fun keyDown(keycode: Int): Boolean {
                when (keycode) {
                    Input.Keys.W, Input.Keys.UP -> if (driver) { gas = true; network.send("GAS") }
                    Input.Keys.S, Input.Keys.DOWN -> if (driver) { gas = false; network.send("STOP") }
                    Input.Keys.A, Input.Keys.LEFT -> if (driver) network.send("TURN LEFT")
                    Input.Keys.D, Input.Keys.RIGHT -> if (driver) network.send("TURN RIGHT")
                    Input.Keys.SPACE -> if (!driver) network.send("SHOOT")
                    Input.Keys.G -> if (driver) network.send("GRENADE")
                    Input.Keys.M -> if (driver) network.send("MINE")
                    Input.Keys.ESCAPE -> { network.close(); game.screen = LobbyScreen(game) }
                }; return false
            }
            override fun keyUp(keycode: Int): Boolean { if (driver && (keycode == Input.Keys.W || keycode == Input.Keys.UP)) { gas = false; network.send("STOP") }; return false }
        }
        Gdx.input.inputProcessor = InputMultiplexer(stage, lookInput)
    }

    private fun button(text: String, action: () -> Unit) = TextButton(text, UiAssets.skin).also {
        it.addListener(object : ClickListener() { override fun clicked(event: InputEvent?, x: Float, y: Float) = action() })
    }

    fun updateState(newState: GameState) { state = newState }
    fun setGameOver(win: Boolean) { status.setText(if (win) "ПОБЕДА — МОНСТР УНИЧТОЖЕН" else "ПОРАЖЕНИЕ — МАШИНА ИЛИ КОМАНДА ПОТЕРЯНА") }

    override fun render(delta: Float) {
        ScreenUtils.clear(0.025f, 0.035f, 0.05f, 1f, true)
        val s = state
        val yaw = Math.toRadians((s.carYaw + lookYaw).toDouble())
        val pitch = Math.toRadians(lookPitch.toDouble())
        val seatOffset = if (driver) -0.45f else (-0.65f + ((myId - 1).coerceIn(0, 3) * 0.42f))
        camera.position.set(s.carX + seatOffset, 2.15f, s.carZ - 0.25f)
        camera.direction.set(sin(yaw).toFloat() * cos(pitch).toFloat(), sin(pitch).toFloat(), cos(yaw).toFloat() * cos(pitch).toFloat()).nor()
        camera.up.set(Vector3.Y); camera.update()
        batch.begin(camera)
        for (i in -2..3) {
            val z = s.carZ + i * 32f + 16f
            renderModel(roadModel, s.carX, -0.18f, z)
            for (j in -4..4) renderModel(stripeModel, s.carX + j * 3f, -0.035f, z - 10f)
        }
        renderModel(hoodModel, s.carX, 1.35f, s.carZ + 1.35f)
        renderModel(carModel, s.carX, -20f, s.carZ)
        renderModel(bigModel, s.bigX, 2.4f, s.bigZ)
        s.monsters.forEach { renderModel(monsterModel, it.x, 0.8f, it.z) }
        batch.end()
        val me = s.players.firstOrNull { it.id == myId }
        hud.setText("${s.phase}   ${s.timeLeft / 60}:${(s.timeLeft % 60).toString().padStart(2, '0')}\nМАШИНА ${s.carHp}%   КОМАНДА ${s.teamHp}%   МОНСТРЫ ${s.monsters.size}\n${if (driver) "Гранаты ${me?.grenades ?: 3} · Мины ${me?.mines ?: 2}" else "Патроны ${me?.ammo ?: 30}"}   Код $roomCode")
        stage.act(delta); stage.draw()
    }

    private fun renderModel(model: Model, x: Float, y: Float, z: Float) {
        val instance = ModelInstance(model); instance.transform.setToTranslation(x, y, z); batch.render(instance, environment)
    }
    override fun resize(width: Int, height: Int) { camera.viewportWidth = width.toFloat(); camera.viewportHeight = height.toFloat(); camera.update(); stage.viewport.update(width, height, true) }
    override fun show() {}
    override fun hide() {}
    override fun pause() {}
    override fun resume() {}
    override fun dispose() { if (!disposed) { disposed = true; network.close(); batch.dispose(); models.forEach { it.dispose() }; stage.dispose() } }
}
